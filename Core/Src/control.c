/**********************************************************************************
 * control.c
 * 
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 12/2/26
 * 
 * Version: 0.1 v68
 * 
 * Function:
 **********************************************************************************/
#include <stdint.h>
#include <string.h>     /* memcpy, memcmp */
#include "stm32h5xx.h"
#include "sys_params.h"
#include "main.h"
#include "flash.h"
#include "canDefinitions.h"

#include "lv_charge.h"
#include "pwm.h"
#include "shutdown_log.h"
#include "channel_control.h"
#include "control.h"
#include "can.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
typedef struct {
    PDB_ParamSet ps;
    CAN_Bus_t    bus;                       /* reply goes back on the bus it came in on */
} param_msg_t;

static QueueHandle_t param_queue;           /* CAN rx -> PDB_CTRL_Task, param_msg_t */
static volatile uint32_t param_dropped;     /* queue was full */
static SemaphoreHandle_t state_mutex;
TaskHandle_t pdb_ctrl_task_handle;

#define PARAM_QUEUE_LEN     8U

/* PDB_CTRL_Task notification bits */
#define CTRL_EVT_PARAM          (1U << 0)   /* param_queue has a message */
#define CTRL_EVT_CHARGE_END     (1U << 1)   /* LV charging ended, restart the channels */

/* Param change reply, PDB_ParamReveal. Param IDs are 15 bits, so bit 15 of the
 * reply ID flags an error and setValue carries the code instead of a value. */
#define PARAM_REVEAL_ERR        (0x8000U)
#define PARAM_ERR_UNKNOWN_ID    (1U)
#define PARAM_ERR_DAC           (2U)

/**********************************************************************************
 * PDB_state_change
 * 
 * Function:
 **********************************************************************************/
int PDB_state_change(PDB_OP_STATE_t next_state, uint16_t new_shutdown) {
    /* If new shut down tap change the bit mask, bit 15 set = cleared */
    if (new_shutdown != NULL_SHUTDOWN) {
        if (new_shutdown & (1U << 15)) {
            new_shutdown = new_shutdown & ~(1U << 15);
            PDB_state.shutdown_state = ~(1 << new_shutdown) & PDB_state.shutdown_state;

        } else {
            PDB_state.shutdown_state = (1 << new_shutdown) | PDB_state.shutdown_state;
        }
        return 0;
    }
    PDB_OP_STATE_t prev = PDB_state.op_state;

    switch (next_state) {
        case PDB_STATE_CH_SHUTDOWN:
            PDB_CHANNEL_SHUTDOWN();
            PDB_state.op_state = PDB_STATE_CH_SHUTDOWN;
            break;
        case PDB_STATE_INIT:
            PDB_state.op_state = PDB_STATE_STARTUP;
            PDB_STARTUP();
            pwm_set_duty_fan((uint8_t)pdb_settings.params.fan_pwm_duty);
            pump_wakeup((uint8_t)pdb_settings.params.pump_pwm_duty);
            PDB_state.op_state = PDB_STATE_RUNNING;
            /* forbidden TODO change this */

            break;
        case PDB_STATE_IDLE:                /* LV charging: every channel off */
            PDB_CHANNEL_SHUTDOWN();
            PDB_state.op_state = PDB_STATE_IDLE;
            /* try and restart */
            // vTaskDelay(pdMS_TO_TICKS(250));
            // PDB_state_change(PDB_STATE_INIT, NULL_SHUTDOWN);
            break;
        default:
            break;
    }
    return 0;
}

/**********************************************************************************
 * control_init
 * 
 * Function:
 **********************************************************************************/
void control_init(void) {                   /* call from main.c before vTaskStartScheduler() */
    param_queue = xQueueCreate(PARAM_QUEUE_LEN, sizeof(param_msg_t));
    configASSERT(param_queue != NULL);
}



/**********************************************************************************
 * Shared_processCAN
 * 
 * Function:
 **********************************************************************************/
void Shared_processCAN(CAN_Message_t *msg) {
    switch (msg->id) {
    case PDB_CANID_PARAM_CHANGE: {          /* set + apply + reply in PDB_CTRL_Task */
        param_msg_t m = { .bus = (CAN_Bus_t)msg->bus_id };
        memcpy(&m.ps, msg->data, sizeof m.ps);
        if (xQueueSend(param_queue, &m, 0) != pdTRUE) {
            param_dropped++;
        } else if (pdb_ctrl_task_handle != NULL) {
            xTaskNotify(pdb_ctrl_task_handle, CTRL_EVT_PARAM, eSetBits);
        }
        break;
    }
    case PDB_CANID_PARAM_REQUEST: {
        PDB_ParamReq rq;
        memcpy(&rq, msg->data, sizeof rq);
        PDB_ParamReveal rv = { .id = rq.id };
        uint32_t val;
        if (settings_get(rq.id, &val) != 0) {
            break;                          /* unknown ID: no reply */
        }
        rv.setValue = val;                  /* via a local: setValue is in a packed struct */
        CAN_sendmessage(msg->bus_id == CAN1_BUS ? FDCAN1 : FDCAN2, /* selects bus */
                        PDB_CANID_PARAM_REVEAL, sizeof rv, (uint8_t *)&rv);
        break;
    }
    default:
        break;      /* garbage */
    }
}

/* Param ID groups, upper nibble of the ID (definitions/nodes/pdb.csv) */
#define PARAM_TYPE_MASK     (0xF0U)
#define PARAM_IDX_MASK      (0x0FU)
#define DAC_CH_PARAM        (0x00U)     /* 0x00-0x05 CH1-CH6 limits */
#define DELAY_PARAM         (0x10U)     /* 0x10-0x17 startup delays */
#define CTRL_PARAM          (0x20U)     /* 0x20-0x28 controllable */
#define LOG_PARAM           (0x30U)     /* 0x30-0x38 logged */
#define LAMP_PARAM          (0x40U)     /* 0x40-0x47 lamp check */
#define LV_PARAM            (0x50U)     /* 0x50 high, 0x51 low */
#define PWM_PARAM           (0x60U)     /* 0x60 fan duty, 0x61 pump duty, 0x62 fan freq */
#define ADC_PARAM           (0x70U)     /* 0x70 sample us, 0x71 oversample, 0x72 prescaler */
#define DAC_RAIL_PARAM      (0x80U)     /* 0x80 12V, 0x81 5V limits */

/* TODO: add commands for reset from CAN */
// #define PDB_SHUTDOWN        (0x90U)
// #define PDB_RESTART         (0xA0U)
// #define PDB_ADC_RESTART

/**********************************************************************************
 * param_change
 *
 * Function:
 *      Applies a param that settings_set() already wrote to pdb_settings. Only
 *      settings that are read once at init need anything done here; the rest are
 *      read where they're used.
 *      
 *
 * Returns:
 *      0 = ok, -1 = unknown ID, -2 = DAC write/read-back failed
 **********************************************************************************/
int param_change(PDB_ParamSet ps) {
    const PDB_PARAMS_t *p = &pdb_settings.params;
    uint16_t id = ps.id;

    /* unknown id */
    if (id > 0xFFU) {
        return -1;
    }

    switch (id & PARAM_TYPE_MASK) {
        case DAC_CH_PARAM:
        case DAC_RAIL_PARAM:   /* rewrites all 8 limits, Would like individual ctrl though */
            return (efuse_cur_ctrl() == 0U) ? 0 : -2;

        case DELAY_PARAM:
        case LAMP_PARAM:
            return 0;                       /* only used by the startup sequence */

        case CTRL_PARAM:
        case LOG_PARAM:
            return 0;                       /* read live */

        case LV_PARAM:
            lv_charge_init();               /* re-caches thresh_high/low */
            return 0;

        case PWM_PARAM:
            switch (id & PARAM_IDX_MASK) {
                case 0x0U: pwm_set_duty_fan((uint8_t)p->fan_pwm_duty);   return 0;
                case 0x1U: pwm_set_duty_pump((uint8_t)p->pump_pwm_duty); return 0;
                case 0x2U: return 0;        /* TODO: fan freq, no runtime setter yet, applies next boot */
                default:   return -1;
            }

        case ADC_PARAM:
            return 0;                       /* TODO: ADC re-init, applies next boot */

        default:
            return -1;
    }
}

/**********************************************************************************
 * param_reply
 *
 * Function:
 *      Sends PDB_ParamReveal on the bus the change came in on.
 **********************************************************************************/
static void param_reply(CAN_Bus_t bus, uint16_t id, uint32_t value) {
    PDB_ParamReveal rv = { .id = id };
    rv.setValue = value;                    /* via a local: setValue is in a packed struct */
    CAN_sendmessage(bus == CAN1_BUS ? FDCAN1 : FDCAN2,
                    PDB_CANID_PARAM_REVEAL, sizeof rv, (uint8_t *)&rv);
}

/**********************************************************************************
 * PDB_charge_ended
 *
 * Function:
 *      Tells PDB_CTRL_Task that LV charging ended so it restarts the channels.
 *      Safe from tasks and ISRs. The restart can't run in the caller: PDB_STARTUP
 *      blocks with vTaskDelay (illegal in an ISR, stalls logging in Current_Log_Task).
 **********************************************************************************/
void PDB_charge_ended(void) {
    if (pdb_ctrl_task_handle == NULL) {
        return;
    }
    if (xPortIsInsideInterrupt()) {
        BaseType_t woken = pdFALSE;
        xTaskNotifyFromISR(pdb_ctrl_task_handle, CTRL_EVT_CHARGE_END, eSetBits, &woken);
        portYIELD_FROM_ISR(woken);
    } else {
        xTaskNotify(pdb_ctrl_task_handle, CTRL_EVT_CHARGE_END, eSetBits);
    }
}

/********************************** FreeRTOS Tasks ********************************/

/**********************************************************************************
 * PDB_CTRL_Task
 *
 * Function:
 *      PDB state machine and system parameter controller.
 *      
 *      CanRxTask-> Shared_processCAN-> PDB_CTRL_Task-> param_change...
 *      -> make the requested changes
 *
 *      Wakes on task notification bits: CTRL_EVT_PARAM (param_queue has messages)
 *      and CTRL_EVT_CHARGE_END (LV charging ended, run the startup sequence again).
 **********************************************************************************/
void PDB_CTRL_Task(void *params) {
    (void)params;
    param_msg_t msg;
    uint32_t    evt;

    PDB_state_change(PDB_STATE_INIT, NULL_SHUTDOWN); /* start here */
    for (;;) {
        xTaskNotifyWait(0, UINT32_MAX, &evt, portMAX_DELAY);

        /* Charging may have started again since the event was sent */
        if ((evt & CTRL_EVT_CHARGE_END) && !PDB_state.charging) {
            PDB_state_change(PDB_STATE_INIT, NULL_SHUTDOWN);
        }

        /* Drain every queued param, not just one per notification */
        while (xQueueReceive(param_queue, &msg, 0) == pdTRUE) {
            uint16_t id = msg.ps.id;

            /* Set RAM, unknown ID never reaches flash or hardware */
            if (settings_set(id, msg.ps.setValue) != 0) {
                param_reply(msg.bus, id | PARAM_REVEAL_ERR, PARAM_ERR_UNKNOWN_ID);
                continue;
            }
            if (msg.ps.write) {
                xTaskNotifyGive(flash_task_handle); /* wakes FLASH_Save_Task */
            }

            /* Execute Change */
            int status = param_change(msg.ps);

            /* handle failures */
            if (status == -1) {
                param_reply(msg.bus, id | PARAM_REVEAL_ERR, PARAM_ERR_UNKNOWN_ID);

            } else if (status == -2) {
                param_reply(msg.bus, id | PARAM_REVEAL_ERR, PARAM_ERR_DAC);

            } else {
                /* Echo what's in RAM, an out-of-range value was dropped so this shows the old one */
                uint32_t val;
                if (settings_get(id, &val) == 0) {
                    param_reply(msg.bus, id, val);
                }
            }
        }
    }
}
