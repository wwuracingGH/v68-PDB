/**********************************************************************************
 * hw_test.c
 *
 * Author:  WWU FSAE
 *          Jackson Newman
 *
 * Last Updated: 11/29/26
 *
 * Version: 0.1 v68
 *
 * Function:
 *      Bench bring-up harness, only built with `make HW_TEST=1`. HW_TEST.md has the
 *      procedure and tools/pdb_hwtest.py speaks the protocol.
 *
 *      Boot: LED walks R, G, B, white (checks colour order), turns blue while the
 *      self-test runs, then green = pass, red = DAC problem, yellow = no CAN bus with
 *      a working transceiver loop. Results are in hwt_report for the debugger and go
 *      out as SELFTEST replies on both buses.
 *
 *      Channels stay off in this build until a command turns them on (PDB_CTRL_Task
 *      skips the startup sequence). Everything else runs as normal: Current_Log_Task,
 *      Shutdown_Log_Task, param change/request, flash save, LV charge.
 *
 *      Frames, 8 bytes, little endian:
 *          0x3F0 command: [op][args...]
 *          0x3F1 reply:   [op][idx][payload 6]      ok, idx = frame number
 *                         [op | 0x80][err][payload] error, err = hwt_err_t
 *      The op list below has each op's args and reply payload.
 **********************************************************************************/
#ifdef HW_TEST

#include <stdint.h>
#include <string.h>
#include "stm32h5xx.h"
#include "main.h"
#include "sys_params.h"
#include "hw_test.h"
#include "can.h"
#include "channel_control.h"
#include "control.h"
#include "shutdown_log.h"
#include "adc_dma.h"
#include "adr_led.h"
#include "flash.h"
#include "lv_charge.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

/******************************** Protocol ******************************************/
typedef enum {
    HWT_OP_PING      = 0x00,  /* -> [uptime ms u32] */
    HWT_OP_SELFTEST  = 0x01,  /* rerun -> 3 frames, see selftest_reply() */
    HWT_OP_CH_SET    = 0x10,  /* [ch 1-8, 9 = LV charge path][0/1] -> [ch states][charge] */
    HWT_OP_ALL_OFF   = 0x11,  /* PDB_CHANNEL_SHUTDOWN() -> [ch states][charge] */
    HWT_OP_STARTUP   = 0x12,  /* real PDB_STARTUP from the delay params, replies when done */
    HWT_OP_DAC_SET   = 0x20,  /* [pin 0-7 = VOUTA-H][code u16] -> [pin][readback u16][config u16] */
    HWT_OP_DAC_REG   = 0x21,  /* [reg] -> [reg][raw u16] */
    HWT_OP_DAC_APPLY = 0x22,  /* efuse_cur_ctrl() from pdb_settings -> [fail mask][config u16] */
    HWT_OP_LED       = 0x30,  /* [idx, 0xFF = all][r][g][b] */
    HWT_OP_ADC       = 0x40,  /* -> 4 frames of 3 raw counts u16, see op_adc() */
    HWT_OP_SHUTDOWN  = 0x50,  /* -> [pin levels][tracked state u16][dropped u16] */
    HWT_OP_CAN_STAT  = 0x60,  /* -> frame per bus: [PSR & 0xFF][TEC][REC][INIT][rx dropped u16] */
    HWT_OP_DEFAULTS  = 0x70,  /* [1 = also save] -> [DAC fail mask][save rc i8] */
    HWT_OP_HEARTBEAT = 0x7E,  /* PDB -> PC every 500 ms: [ch states][levels][tracked][charging][uptime s u16] */
    HWT_OP_RESET     = 0x7F,  /* replies, then NVIC_SystemReset() */
} hwt_op_t;

typedef enum {
    HWT_ERR_ARGS     = 1,
    HWT_ERR_I2C      = 2,
    HWT_ERR_READBACK = 3,
    HWT_ERR_UNKNOWN  = 4,
} hwt_err_t;

#define HWT_ERR_FLAG        0x80U
#define HWT_HEARTBEAT_MS    500U
#define HWT_POLL_MS         20U
#define HWT_QUEUE_LEN       8U

/* CAN self-test result per bus, from FDCAN PSR.LEC after sending one frame */
typedef enum {
    HWT_CAN_OK       = 0,     /* another node ACKed / clean traffic: bus works */
    HWT_CAN_NO_ACK   = 1,     /* TX comes back on RX but nobody ACKs: transceiver OK, no other node */
    HWT_CAN_NO_XCVR  = 2,     /* bit errors: TX isn't seen on RX (no transceiver, standby, unpowered) */
    HWT_CAN_BUS_ERR  = 3,     /* stuff/form/CRC errors: baud mismatch, noise, termination */
    HWT_CAN_BUS_OFF  = 4,
    HWT_CAN_NO_EVENT = 5,     /* nothing happened on the bus at all */
} hwt_can_t;

/******************************** Debugger front end ********************************/
/* Self-test results, read them in the debugger (Live Expressions / watch) */
typedef struct {
    uint32_t runs;
    uint32_t sysclk_hz;
    /* DAC53608 on I2C1 */
    uint8_t  dac_ack;               /* 1 = ACK at dac_addr (channel_control.c) */
    uint8_t  dac_other_addr;        /* dac_addr silent: first address that ACKed (past the 0x47 broadcast,
                                       0x47 if only that did), 0 none, 0xFF bus stuck */
    uint8_t  dac_id_ok;
    uint16_t dac_status_reg;        /* STATUS/TRIGGER, ID in bits 11:6 (0x0C = DAC53608) */
    uint8_t  dac_rb_fail;           /* bit n = VOUTn pattern write/read-back failed */
    uint8_t  dac_rb_skipped;        /* bit n = VOUTn not pattern tested (rail, or its channel was on) */
    uint8_t  dac_apply_fail;        /* efuse_cur_ctrl() after the patterns, bit n = PDB_DAC_t n */
    uint16_t dac_config_reg;        /* DEVICE_CONFIG after that, bit n = VOUTn powered down */
    /* CAN, index = CAN_Bus_t */
    uint8_t  can_result[CAN_NUM_BUSES];     /* hwt_can_t */
    uint8_t  can_lec[CAN_NUM_BUSES];
    uint8_t  can_tec[CAN_NUM_BUSES];
    uint8_t  can_was_bus_off[CAN_NUM_BUSES];
    /* Inputs at the time of the test */
    uint8_t  ch_states;             /* bit n = CH(n+1) enable high */
    uint16_t adc_raw[PDB_NUM_CHANNELS];     /* PDB_Channel_t order */
    uint16_t adc2_charge_raw;
    uint8_t  sd_levels;             /* bit n = shutdown_t n pin high */
    uint8_t  pass;                  /* DAC fully good and at least one CAN loop works */
} hwt_report_t;

hwt_report_t hwt_report;

/* Command mailbox: halt, write cmd[] (same bytes as a 0x3F0 frame), set go = 1, run.
 * Replies land in reply[0 .. n_reply-1] (same bytes as 0x3F1 frames) */
typedef struct {
    uint8_t go;
    uint8_t cmd[8];
    uint8_t n_reply;
    uint8_t reply[4][8];
} hwt_dbg_t;

volatile hwt_dbg_t hwt_dbg;

/******************************** Internals *****************************************/
typedef enum {
    SINK_CAN1 = CAN1_BUS,
    SINK_CAN2 = CAN2_BUS,
    SINK_DBG,
} hwt_sink_t;

typedef struct {
    uint8_t bus;
    uint8_t data[8];
} hwt_cmd_t;

static QueueHandle_t hwt_queue;
static FDCAN_GlobalTypeDef *const can_periph[CAN_NUM_BUSES] = { FDCAN1, FDCAN2 };

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

/**********************************************************************************
 * reply
 *
 * Function:
 *      One 0x3F1 frame, [b0][b1][payload 6], to a CAN bus or the debugger mailbox.
 **********************************************************************************/
static void reply(hwt_sink_t sink, uint8_t b0, uint8_t b1, const uint8_t payload[6]) {
    uint8_t f[8] = { b0, b1 };
    memcpy(&f[2], payload, 6);

    if (sink == SINK_DBG) {
        if (b1 < 4U || (b0 & HWT_ERR_FLAG)) {
            uint8_t slot = (b0 & HWT_ERR_FLAG) ? 0U : b1;
            for (uint32_t i = 0; i < 8U; i++) hwt_dbg.reply[slot][i] = f[i];
            if (hwt_dbg.n_reply < slot + 1U) hwt_dbg.n_reply = slot + 1U;
        }
        return;
    }
    CAN_sendmessage(can_periph[sink], HWT_CANID_REPLY, 8, f);
}

static void reply_err(hwt_sink_t sink, uint8_t op, hwt_err_t err, const uint8_t payload[6]) {
    reply(sink, op | HWT_ERR_FLAG, (uint8_t)err, payload);
}

static uint8_t sd_levels(void) {
    uint8_t l = 0;
    for (uint32_t s = 0; s < SHUTDOWN_NUM; s++) {
        if (shutdown_read((shutdown_t)s)) l |= (uint8_t)(1U << s);
    }
    return l;
}

static uint8_t charge_on(void) {
    return (CHAR_CTRL_GPIO_Port->ODR & CHAR_CTRL_Pin) ? 1U : 0U;
}

static void led_all(uint8_t r, uint8_t g, uint8_t b) {
    for (uint32_t i = 0; i < 10U && adr_led_busy(); i++) vTaskDelay(1);
    adr_led_set_all(r, g, b);
    adr_led_update();
}

/**********************************************************************************
 * can_probe
 *
 * Function:
 *      Brings a bus back from bus-off, clears LEC (reading PSR sets it to 7), sends
 *      one frame and reads what the bus did with it 20 ms later. Works with no other
 *      node on the bus: an ACK error still proves TX -> transceiver -> RX.
 **********************************************************************************/
static void can_recover(FDCAN_GlobalTypeDef *fd) {
    /* Bus-off sets INIT and stops the node, clearing it rejoins after 129 x 11 recessive bits */
    if (fd->CCCR & FDCAN_CCCR_INIT) {
        fd->CCCR &= ~FDCAN_CCCR_INIT;
    }
}

static void can_probe(CAN_Bus_t bus, hwt_report_t *r) {
    FDCAN_GlobalTypeDef *fd = can_periph[bus];

    r->can_was_bus_off[bus] = (fd->PSR & FDCAN_PSR_BO_Msk) ? 1U : 0U;
    if (r->can_was_bus_off[bus]) {
        can_recover(fd);
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    (void)fd->PSR;
    uint8_t f[6] = { 0 };
    put32(f, xTaskGetTickCount());
    reply((hwt_sink_t)bus, HWT_OP_PING, 0, f);
    vTaskDelay(pdMS_TO_TICKS(20));

    uint32_t psr = fd->PSR;
    uint8_t  lec = (uint8_t)(psr & FDCAN_PSR_LEC_Msk);
    r->can_lec[bus] = lec;
    r->can_tec[bus] = (uint8_t)((fd->ECR & FDCAN_ECR_TEC_Msk) >> FDCAN_ECR_TEC_Pos);

    if (lec == 4U || lec == 5U)          r->can_result[bus] = HWT_CAN_NO_XCVR;
    else if (psr & FDCAN_PSR_BO_Msk)     r->can_result[bus] = HWT_CAN_BUS_OFF;
    else if (lec == 0U)                  r->can_result[bus] = HWT_CAN_OK;
    else if (lec == 3U)                  r->can_result[bus] = HWT_CAN_NO_ACK;
    else if (lec == 7U)                  r->can_result[bus] = HWT_CAN_NO_EVENT;
    else                                 r->can_result[bus] = HWT_CAN_BUS_ERR;
}

/**********************************************************************************
 * selftest
 *
 * Function:
 *      Everything the board can check on itself:
 *      DAC: ACK (scans the bus if dac_addr is silent), device ID, two bit patterns
 *           (0x155, 0x2AA) written and read back on every pin whose channel is off,
 *           then the real limits put back with efuse_cur_ctrl(). VOUTA/B are skipped:
 *           the 12V/5V rails are always on and a pattern would move their limit.
 *      CAN: can_probe() on both buses.
 *      Snapshot of channel states, ADC counts and shutdown pin levels.
 **********************************************************************************/
static void selftest(void) {
    static const uint16_t patterns[] = { 0x155U, 0x2AAU };
    hwt_report_t r = { .runs = hwt_report.runs + 1U, .sysclk_hz = SystemCoreClock };

    r.ch_states = PDB_channel_states();

    /* DAC */
    r.dac_ack   = dac_probe(&r.dac_other_addr);
    r.dac_id_ok = dac_check_id(&r.dac_status_reg);
    for (uint32_t d = 0; d < PDB_NUM_DAC; d++) {
        uint8_t pin = dac_vout((PDB_DAC_t)d);
        if (d < PDB_DAC_CH1 || (r.ch_states & (1U << (d - PDB_DAC_CH1)))) {
            r.dac_rb_skipped |= (uint8_t)(1U << pin);
            continue;
        }
        for (uint32_t p = 0; p < sizeof patterns / sizeof patterns[0]; p++) {
            uint16_t rb;
            if (dac_set_vout(pin, patterns[p], &rb) != 0) {
                r.dac_rb_fail |= (uint8_t)(1U << pin);
                break;
            }
        }
    }
    r.dac_apply_fail = efuse_cur_ctrl();
    (void)dac_read_reg(DAC_REG_DEVICE_CONFIG, &r.dac_config_reg);

    /* CAN */
    can_probe(CAN1_BUS, &r);
    can_probe(CAN2_BUS, &r);

    /* Inputs */
    adc_snapshot(r.adc_raw);
    r.adc2_charge_raw = adc2_read();
    r.sd_levels       = sd_levels();

    uint8_t can_ok = 0;
    for (uint32_t b = 0; b < CAN_NUM_BUSES; b++) {
        if (r.can_result[b] == HWT_CAN_OK || r.can_result[b] == HWT_CAN_NO_ACK) can_ok = 1;
    }
    r.pass = r.dac_ack && r.dac_id_ok && !r.dac_rb_fail && !r.dac_apply_fail && can_ok;

    hwt_report = r;
}

static void selftest_led(void) {
    const hwt_report_t *r = &hwt_report;
    uint8_t dac_ok = r->dac_ack && r->dac_id_ok && !r->dac_rb_fail && !r->dac_apply_fail;
    if (r->pass)     led_all(0, 255, 0);        /* green */
    else if (!dac_ok) led_all(255, 0, 0);       /* red: DAC */
    else             led_all(255, 160, 0);      /* yellow: CAN */
}

static void selftest_reply(hwt_sink_t sink) {
    const hwt_report_t *r = &hwt_report;
    uint8_t p[6];

    p[0] = r->dac_ack;  p[1] = r->dac_id_ok;  p[2] = r->dac_rb_fail;  p[3] = r->dac_apply_fail;
    put16(&p[4], r->dac_status_reg);
    reply(sink, HWT_OP_SELFTEST, 0, p);

    p[0] = r->can_result[CAN1_BUS];  p[1] = r->can_lec[CAN1_BUS];  p[2] = r->can_tec[CAN1_BUS];
    p[3] = r->can_result[CAN2_BUS];  p[4] = r->can_lec[CAN2_BUS];  p[5] = r->can_tec[CAN2_BUS];
    reply(sink, HWT_OP_SELFTEST, 1, p);

    p[0] = r->pass;  p[1] = r->sd_levels;  p[2] = r->ch_states;
    p[3] = (uint8_t)(r->sysclk_hz / 1000000UL);
    p[4] = r->dac_other_addr;  p[5] = (uint8_t)r->dac_config_reg;
    reply(sink, HWT_OP_SELFTEST, 2, p);
}

/**********************************************************************************
 * Op handlers
 **********************************************************************************/
static void ch_reply(hwt_sink_t sink, uint8_t op) {
    uint8_t p[6] = { PDB_channel_states(), charge_on() };
    reply(sink, op, 0, p);
}

/* Raw counts, 3 per frame: CH1-3, CH4-6, CH7 CH8 BUS_CUR, BUS_VOLT CHARGE_VOLT(ADC2) 0 */
static void op_adc(hwt_sink_t sink) {
    uint16_t v[12] = { 0 };
    adc_snapshot(v);                    /* v[0..9] = PDB_Channel_t */
    v[PDB_NUM_CHANNELS] = adc2_read();

    for (uint32_t f = 0; f < 4U; f++) {
        uint8_t p[6];
        for (uint32_t i = 0; i < 3U; i++) put16(&p[2U * i], v[3U * f + i]);
        reply(sink, HWT_OP_ADC, (uint8_t)f, p);
    }
}

static void op_can_stat(hwt_sink_t sink) {
    for (uint32_t b = 0; b < CAN_NUM_BUSES; b++) {
        FDCAN_GlobalTypeDef *fd = can_periph[b];
        uint32_t ecr = fd->ECR;
        uint8_t  p[6] = {
            (uint8_t)fd->PSR,
            (uint8_t)((ecr & FDCAN_ECR_TEC_Msk) >> FDCAN_ECR_TEC_Pos),
            (uint8_t)((ecr & FDCAN_ECR_REC_Msk) >> FDCAN_ECR_REC_Pos),
            (fd->CCCR & FDCAN_CCCR_INIT) ? 1U : 0U,
        };
        put16(&p[4], (uint16_t)CAN_rxDropped((uint16_t)b));
        reply(sink, HWT_OP_CAN_STAT, (uint8_t)b, p);
    }
}

static void dispatch(hwt_sink_t sink, const uint8_t c[8]) {
    uint8_t  op   = c[0];
    uint8_t  p[6] = { 0 };

    switch (op) {
    case HWT_OP_PING:
        put32(p, xTaskGetTickCount());
        reply(sink, op, 0, p);
        break;

    case HWT_OP_SELFTEST:
        led_all(0, 0, 255);
        selftest();
        selftest_led();
        selftest_reply(sink);
        break;

    case HWT_OP_CH_SET:
        if (c[1] < 1U || c[1] > PDB_NUM_CTRL) {
            reply_err(sink, op, HWT_ERR_ARGS, p);
            break;
        }
        PDB_CHANNEL_CTRL_REQ((PDB_CTRL_t)(c[1] - 1U), c[2]);
        ch_reply(sink, op);
        break;

    case HWT_OP_ALL_OFF:
        PDB_CHANNEL_SHUTDOWN();
        ch_reply(sink, op);
        break;

    case HWT_OP_STARTUP:
        PDB_state_change(PDB_STATE_INIT, NULL_SHUTDOWN);
        ch_reply(sink, op);
        break;

    case HWT_OP_DAC_SET: {
        uint16_t code = (uint16_t)(c[2] | (c[3] << 8)), rb = 0, cfg = 0;
        int rc = dac_set_vout(c[1], code, &rb);
        (void)dac_read_reg(DAC_REG_DEVICE_CONFIG, &cfg);
        p[0] = c[1];
        put16(&p[1], rb);
        put16(&p[3], cfg);
        if (rc == 0)        reply(sink, op, 0, p);
        else if (rc == -1)  reply_err(sink, op, HWT_ERR_ARGS, p);
        else if (rc == -3)  reply_err(sink, op, HWT_ERR_READBACK, p);
        else                reply_err(sink, op, HWT_ERR_I2C, p);
        break;
    }

    case HWT_OP_DAC_REG: {
        uint16_t v = 0;
        p[0] = c[1];
        if (dac_read_reg(c[1], &v) != 0) {
            reply_err(sink, op, HWT_ERR_I2C, p);
            break;
        }
        put16(&p[1], v);
        reply(sink, op, 0, p);
        break;
    }

    case HWT_OP_DAC_APPLY: {
        uint16_t cfg = 0;
        p[0] = efuse_cur_ctrl();
        (void)dac_read_reg(DAC_REG_DEVICE_CONFIG, &cfg);
        put16(&p[1], cfg);
        reply(sink, op, 0, p);
        break;
    }

    case HWT_OP_LED:
        for (uint32_t i = 0; i < 10U && adr_led_busy(); i++) vTaskDelay(1);
        if (c[1] == 0xFFU) adr_led_set_all(c[2], c[3], c[4]);
        else               adr_led_set(c[1], c[2], c[3], c[4]);
        adr_led_update();
        reply(sink, op, 0, p);
        break;

    case HWT_OP_ADC:
        op_adc(sink);
        break;

    case HWT_OP_SHUTDOWN:
        p[0] = sd_levels();
        put16(&p[1], PDB_state.shutdown_state);
        put16(&p[3], (uint16_t)shutdown_dropped());
        reply(sink, op, 0, p);
        break;

    case HWT_OP_CAN_STAT:
        op_can_stat(sink);
        break;

    case HWT_OP_DEFAULTS:
        settings_reset_defaults();
        p[0] = efuse_cur_ctrl();
        lv_charge_init();
        p[1] = (uint8_t)(int8_t)(c[1] ? settings_save() : 0);
        reply(sink, op, 0, p);
        break;

    case HWT_OP_RESET:
        reply(sink, op, 0, p);
        vTaskDelay(pdMS_TO_TICKS(20));      /* let the reply leave */
        NVIC_SystemReset();
        break;

    default:
        p[0] = op;
        reply_err(sink, op, HWT_ERR_UNKNOWN, p);
        break;
    }
}

static void heartbeat(void) {
    uint8_t p[6] = {
        PDB_channel_states(),
        sd_levels(),
        (uint8_t)PDB_state.shutdown_state,
        PDB_state.charging,
    };
    put16(&p[4], (uint16_t)(xTaskGetTickCount() / configTICK_RATE_HZ));

    for (uint32_t b = 0; b < CAN_NUM_BUSES; b++) {
        can_recover(can_periph[b]);         /* test build only: keep retrying a bus-off bus */
        reply((hwt_sink_t)b, HWT_OP_HEARTBEAT, 0, p);
    }
}

/********************************** Public ****************************************/
void hw_test_init(void) {
    hwt_queue = xQueueCreate(HWT_QUEUE_LEN, sizeof(hwt_cmd_t));
    configASSERT(hwt_queue != NULL);
}

/* CAN rx task context: hand off so blocking ops (I2C, STARTUP) don't stall CAN rx */
void hw_test_can_rx(const CAN_Message_t *msg) {
    hwt_cmd_t c = { .bus = (uint8_t)msg->bus_id };
    memcpy(c.data, msg->data, (msg->dlc < 8U) ? msg->dlc : 8U);
    (void)xQueueSend(hwt_queue, &c, 0);
}

/********************************** FreeRTOS Tasks ********************************/

/**********************************************************************************
 * HW_Test_Task
 *
 * Function:
 *      LED colour walk, self-test, then serves CAN and debugger commands and sends
 *      the heartbeat on both buses.
 **********************************************************************************/
void HW_Test_Task(void *params) {
    (void)params;
    static const uint8_t walk[][3] = { {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255} };

    vTaskDelay(pdMS_TO_TICKS(100));         /* let the other tasks come up */
    for (uint32_t i = 0; i < sizeof walk / sizeof walk[0]; i++) {
        led_all(walk[i][0], walk[i][1], walk[i][2]);
        vTaskDelay(pdMS_TO_TICKS(400));
    }

    led_all(0, 0, 255);
    selftest();
    selftest_led();
    selftest_reply(SINK_CAN1);
    selftest_reply(SINK_CAN2);

    TickType_t last_hb = xTaskGetTickCount();
    for (;;) {
        hwt_cmd_t c;
        if (xQueueReceive(hwt_queue, &c, pdMS_TO_TICKS(HWT_POLL_MS)) == pdTRUE) {
            dispatch((hwt_sink_t)c.bus, c.data);
        }

        if (hwt_dbg.go) {
            uint8_t cmd[8];
            for (uint32_t i = 0; i < 8U; i++) cmd[i] = hwt_dbg.cmd[i];
            hwt_dbg.n_reply = 0;
            dispatch(SINK_DBG, cmd);
            hwt_dbg.go = 0;
        }

        if (xTaskGetTickCount() - last_hb >= pdMS_TO_TICKS(HWT_HEARTBEAT_MS)) {
            last_hb = xTaskGetTickCount();
            heartbeat();
        }
    }
}

#endif /* HW_TEST */
