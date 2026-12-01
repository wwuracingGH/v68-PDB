/**********************************************************************************
 * channel_control.c
 *
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 11/23/26
 * 
 * Version: 0.1 v68
 * 
 * Function:
 *      Configures each channels current limits and its controlability.
 *      Includes functions to change current limits and toggle a channels state.
 *      DAC53608
 **********************************************************************************/
#include <stdint.h>
#include "stm32h5xx.h"
#include "main.h"

#include "FreeRTOS.h"
#include "channel_control.h"
#include "flash.h"
#include "delay.h"
#include "control.h"              /* PDB_state */

#include "task.h"
#include "timers.h"
#include "queue.h"
#include "semphr.h"
#include "timers.h"
/* Control outputs, all active high. Every control net has a 10k pull-down on the board,
 * so everything is off until the MCU drives it high.
 *  CHARGE  -> EN_UVLO of the LM74801 ideal diode on the LV charge path (Ideal_Diode sheet) */

/* Current limit -> DAC code: CUR_MA_TO_DAC_COUNTS() and its constants live in sys_params.h */

/* Channel param helper */
static const ch_pin_t ctrl_pins[PDB_NUM_CTRL] = {
    [PDB_CH1_CTRL]    = { GPIOB,  12}, 
    [PDB_CH2_CTRL]    = { GPIOA,  7 },
    [PDB_CH3_CTRL]    = { GPIOC,  4 },   /* ANDed with MC_RST (U1) */
    [PDB_CH4_CTRL]    = { GPIOC,  5 },
    [PDB_CH5_CTRL]    = { GPIOB,  0 },
    [PDB_CH6_CTRL]    = { GPIOB,  1 },   /* CH6 output is the SHUTDOWN pin on the output connector */
    [PDB_CH7_CTRL]    = { GPIOB,  2 },
    [PDB_CH8_CTRL]    = { GPIOB, 10 },
    [PDB_CHARGE_CTRL] = { GPIOC, 13 }  /* PC13 might have an issue */
};

/* DAC53608, 8 ch 10-bit I2C DAC (datasheet SLASEQ4A)
 * Frame: [addr+W][cmd][MSB][LSB].
 * All channels power up at 10k to AGND and stay there until their PDN bit is cleared.
 * Wait 5 ms after VDD before talking to it. No EEPROM, codes are 0 after every reset */

/****************************** DAC Commands ************************************************/
#define DAC_CMD_DEVICE_CONFIG   0x01U   /* power down bits, resets to 0x00FF (all channels off) */
#define DAC_CMD_STATUS_TRIGGER  0x02U   /* device ID (read) + soft reset (write), resets to 0x0300 */
#define DAC_CMD_BRDCAST         0x03U   /* write one code to every channel */
#define DAC_CMD_DACA_DATA       0x08U   /* DACA_DATA-DACH_DATA are 0x08-0x0F */
#define DAC_CMD_DAC_DATA(vout)  (DAC_CMD_DACA_DATA + (vout))  /* vout 0-7 = VOUTA-VOUTH */

/* DEVICE_CONFIG bits */
#define DAC_CFG_PDN(ch)         (1U << (ch))    /* 1 = channel ch (0-7) powered down, 10k to AGND */
#define DAC_CFG_PDN_ALL         (1U << 8)       /* 1 Bit 8 powers all channels down */
#define DAC_CFG_ALL_ON          0x0000U         /* All 8 Channel enable */

/* STATUS/TRIGGER bits */
#define DAC_DEVICE_ID_Pos       6U
#define DAC_DEVICE_ID_Msk       (0x3FU << DAC_DEVICE_ID_Pos)
#define DAC_DEVICE_ID_53608     0x0CU           /* 001100. DAC43608 reads 010100 */
#define DAC_SW_RST              0x000AU         /* 1010 in bits 3:0. Datasheet 8.3.4 says "0x1010", the register table says 1010 binary */

/* DACn_DATA / BRDCAST: 10-bit code left aligned in bits 11:2. VOUT = code / 1024 * VREFIN */
#define DAC_DATA_Pos            2U
#define DAC_DATA_MAX            0x3FFU
#define DAC_DATA(code)          ((uint16_t)(((code) & DAC_DATA_MAX) << DAC_DATA_Pos))
#define DAC_DATA_Msk            ((uint16_t)(DAC_DATA_MAX << DAC_DATA_Pos))

/* 7-bit addresses, 1001 + A0 strap. HAL takes them << 1 like the pots */
#define DAC_ADDR_A0_AGND    0x48U
#define DAC_ADDR_A0_VDD     0x49U
#define DAC_ADDR_A0_SDA     0x4AU
#define DAC_ADDR_A0_SCL     0x4BU
#define DAC_ADDR_BRDCAST    0x47U       /* hits every DACx3608 on the bus, write only */

/* One DAC on I2C1. 
 * PDB is configured as such: A0 is on VDD, the DAC ACKs 0x49
 * if A0 is gon ground use 0x48.
static const uint8_t dac_addr = DAC_ADDR_A0_VDD;    /* 1001 001 */

/* DAC53608 pin (0-7 = VOUTA-VOUTH) that drives each limit, indexed by PDB_DAC_t.
 * Picks both the data register and the DEVICE_CONFIG power-down bit.
 * Rev A board: VOUTG and VOUTH are swapped in the layout, VOUTH goes to CH5's
 * ILIM and VOUTG to CH6's. Put CH5 = 6 / CH6 = 7 back on a board that fixes it. */
static const uint8_t dac_vout_map[PDB_NUM_DAC] = {
    [PDB_DAC_12VOUT] = 0,   /* VOUTA */
    [PDB_DAC_5AVOUT] = 1,   /* VOUTB */
    [PDB_DAC_CH1]    = 2,   /* VOUTC */
    [PDB_DAC_CH2]    = 3,   /* VOUTD */
    [PDB_DAC_CH3]    = 4,   /* VOUTE */
    [PDB_DAC_CH4]    = 5,   /* VOUTF */
    [PDB_DAC_CH5]    = 7,   /* VOUTH, Rev A swap */
    [PDB_DAC_CH6]    = 6,   /* VOUTG, Rev A swap */
};

/* END DAC Commands */

#define I2C_TIMEOUT_MS  10U
#define DAC_PWRUP_MS    5U      /* DAC53608: wait 5 ms after VDD before I2C */

I2C_HandleTypeDef hi2c1;

/* I2C1 is shared by PDB_CTRL_Task (param changes) and the bench test task. NULL until
 * the end of channel_ctrl_init(), the init-time writes run before any task exists */
static SemaphoreHandle_t dac_mutex;
static void dac_lock(void)   { if (dac_mutex != NULL) xSemaphoreTake(dac_mutex, portMAX_DELAY); }
static void dac_unlock(void) { if (dac_mutex != NULL) xSemaphoreGive(dac_mutex); }

static HAL_StatusTypeDef dac_write(uint8_t reg, uint16_t val);
static HAL_StatusTypeDef dac_read(uint8_t reg, uint16_t *val);

/**********************************************************************************
 * ch_gpio_init
 *
 * Function:
 *      CH1-CH8 and charge enable pins as push-pull outputs, driven low (off).
 *      Low speed, which also keeps PC13 under its 2 MHz limit
 **********************************************************************************/
static void ch_gpio_init(void) {
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_GPIOCEN;
    (void)RCC->AHB2ENR;
    for (uint32_t ch = 0; ch < PDB_NUM_CTRL; ch++) {
        GPIO_TypeDef *port = ctrl_pins[ch].port;
        uint32_t      pin  = ctrl_pins[ch].pin;

        port->BSRR     = 1U << (pin + 16U);                /* ODR low first so the pin never glitches high */
        port->OTYPER  &= ~(1U << pin);                     /* push-pull */
        port->PUPDR   &= ~(3U << (2U * pin));              /* no pull, board has the pull-down */
        port->OSPEEDR &= ~(3U << (2U * pin));              /* low speed */
        port->MODER    = (port->MODER & ~(3U << (2U * pin)))
                       | (1U << (2U * pin));               /* 01 = output */
    }
    /* LAMP_CHECK_INIT TODO move to a proper place */
    GPIOC->BSRR     = GPIO_BSRR_BR9;                    /* ODR low first so it never glitches high */
    GPIOC->OTYPER  &= ~GPIO_OTYPER_OT9;                 /* push-pull */
    GPIOC->PUPDR   &= ~GPIO_PUPDR_PUPD9;                /* no pull */
    GPIOC->OSPEEDR &= ~GPIO_OSPEEDR_OSPEED9;            /* low speed */
    GPIOC->MODER    = (GPIOC->MODER & ~GPIO_MODER_MODE9)
                    | GPIO_MODER_MODE9_0;               /* 01 = output */
}


/**********************************************************************************
 * HAL_I2C_MspInit
 *
 * Function:
 *      HAL I2C INIT
 **********************************************************************************/
void HAL_I2C_MspInit(I2C_HandleTypeDef* hi2c) {
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};
    if(hi2c->Instance==I2C1) {
        PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_I2C1;
        PeriphClkInitStruct.I2c1ClockSelection = RCC_I2C1CLKSOURCE_HSI;
    if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK) {
      Error_Handler();
    }

    __HAL_RCC_GPIOB_CLK_ENABLE();
    /**I2C1 GPIO Configuration
    PB6     ------> I2C1_SCL
    PB7     ------> I2C1_SDA
    */
    GPIO_InitStruct.Pin = GPIO_PIN_6|GPIO_PIN_7;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* Peripheral clock enable */
    __HAL_RCC_I2C1_CLK_ENABLE();
  }
}

void HAL_I2C_MspDeInit(I2C_HandleTypeDef* hi2c) {
  if(hi2c->Instance==I2C1) {
    /* Peripheral clock disable */
    __HAL_RCC_I2C1_CLK_DISABLE();

    /**I2C1 GPIO Configuration
    PB6     ------> I2C1_SCL
    PB7     ------> I2C1_SDA
    */
    HAL_GPIO_DeInit(GPIOB, GPIO_PIN_6);
    HAL_GPIO_DeInit(GPIOB, GPIO_PIN_7);
  }
}

/**********************************************************************************
 * MX_I2C1_Init
 *
 * Function:
 *      Set up the I2C.
 **********************************************************************************/
static void MX_I2C1_Init(void) {
    hi2c1.Instance = I2C1;
    hi2c1.Init.Timing = 0x10707DBC;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0;
    hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
        Error_Handler();
    }

    /** Configure Analogue filter
     */
    if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK) {
        Error_Handler();
    }

    /** Configure Digital filter
     */
    if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK) {
        Error_Handler();
    }
}

/**********************************************************************************
 * channel_ctrl_init
 *
 * Function:
 *      All channel and charge enables low, I2C1 up, then every eFuse current limit
 *      loaded into the DAC53608 from pdb_settings. Needs delay_init(), HAL_Init() and
 *      settings_load() first.
 *
 * Returns:
 *      efuse_cur_ctrl() status, bitmask of DAC outputs that failed. 0 = all good
 **********************************************************************************/
uint8_t channel_ctrl_init() {
    MX_I2C1_Init();             /* Set up I2C */
    ch_gpio_init();             /* Configure the GPIO for CTRL, all off */
    delay_ms(DAC_PWRUP_MS);     /* DAC power-up time just in case */
    uint8_t status = efuse_cur_ctrl();

    /* Mutex only after the I2C traffic: the first FreeRTOS call masks interrupts until
     * the scheduler starts, which stops the HAL tick the I2C timeouts count on */
    dac_mutex = xSemaphoreCreateMutex();
    configASSERT(dac_mutex != NULL);
    return status;
}

/**********************************************************************************
 * PDB_STARTUP
 *
 * Function:
 *      Turns CH1-CH8 on, each pdb_rt.delay_ms[ch] after this starts, so the order
 *      comes from the delays. CH_CFG_DELAY_NONE channels are left off, the charge
 *      path is lv_charge.c's. Blocks with vTaskDelay so it has to run in a task,
 *      needs high priority
 **********************************************************************************/
void PDB_STARTUP() {
    uint8_t    order[PDB_NUM_OUTPUTS];
    uint32_t   n      = 0;
    TickType_t waited = 0;

    /* Channels that start, sorted by delay (insertion sort, 8 entries) */
    for (uint32_t ch = PDB_CH1_CTRL; ch <= PDB_CH8_CTRL; ch++) {
        if (pdb_settings.params.delay_ms[ch] == CH_CFG_DELAY_NONE) {
            continue;
        }
        uint32_t j = n++;

        while (j > 0U && pdb_settings.params.delay_ms[order[j - 1U]] > pdb_settings.params.delay_ms[ch]) {
            order[j] = order[j - 1U];
            j--;

        }
        order[j] = (uint8_t)ch;
    }

    for (uint32_t i = 0; i < n; i++) {
        TickType_t due = pdMS_TO_TICKS(pdb_settings.params.delay_ms[order[i]]);
        if (due > waited) {
            vTaskDelay(due - waited);
            waited = due;
        }

        /* Charging started during the last delay: leave the rest off.
         * TODO: also return here on a shutdown/fault */
        if (PDB_state.charging) {
            return;
        }
        PDB_CHANNEL_CTRL_REQ((PDB_CTRL_t)order[i], 1);
        if (pdb_settings.params.lamp_check[order[i]]) {
            lamp_check_on();
        }
    }
}

/**********************************************************************************
 * PDB_CHANNEL_CTRL_REQ
 *
 * Function:
 *      Turn one control output on (val != 0) or off: CH1-CH8 or the charge path.
 *      One atomic BSRR write, safe from tasks and ISRs. Out of range values are ignored.
 **********************************************************************************/
void PDB_CHANNEL_CTRL_REQ(PDB_CTRL_t ctrl, uint8_t val) {
    if ((uint32_t)ctrl >= PDB_NUM_CTRL) {
        return;
    }
    GPIO_TypeDef *port = ctrl_pins[ctrl].port;
    uint32_t      pin  = ctrl_pins[ctrl].pin;
    port->BSRR = val ? (1U << pin)              /* on */
                     : (1U << (pin + 16U));     /* off */
}

/**********************************************************************************
 * PDB_channel_states
 *
 * Function:
 *      Bit n = CH(n+1) enable output is on, read back from ODR. For PD_Status.
 **********************************************************************************/
uint8_t PDB_channel_states(void) {
    uint8_t s = 0;
    for (uint32_t ch = PDB_CH1_CTRL; ch <= PDB_CH8_CTRL; ch++) {
        if (ctrl_pins[ch].port->ODR & (1U << ctrl_pins[ch].pin)) s |= (uint8_t)(1U << ch);
    }
    return s;
}

/**********************************************************************************
 * PDB_CHANNEL_SHUTDOWN
 *
 * Function:
 *      Turns every channel (CH1-CH8) off by pulling its eFuse enable low.
 *      Only BSRR writes (one atomic store per channel), no HAL, I2C or FreeRTOS
 *      calls, so it is safe from a task, an ISR or a fault handler.
 *      Leaves the charge path (PDB_CHARGE_CTRL) as it is.
 **********************************************************************************/
void PDB_CHANNEL_SHUTDOWN() {
    for (uint32_t ch = PDB_CH1_CTRL; ch <= PDB_CH8_CTRL; ch++) {
        PDB_CHANNEL_CTRL_REQ((PDB_CTRL_t)ch, 0);
    }
}

/**********************************************************************************
 * efuse_cur_ctrl
 *
 * Function:
 *      Writes every current limit from pdb_settings.params.limit[] (DAC codes, indexed
 *      by PDB_DAC_t) to its pin from dac_vout_map[] and reads each one back. Outputs
 *      that check out are powered up, failed ones stay powered down (10k to AGND,
 *      same as code 0 = highest limit, which is also what a failed write would leave).
 *      Call again after a limit changes. Blocking I2C: init or a task only, never an ISR.
 *
 * Returns:
 *      Bitmask of outputs that failed, bit n = PDB_DAC_t n (bit 0 = 12V, bit 2 = CH1).
 *      0xFF = DAC not responding. 0 = SUCCESS
 **********************************************************************************/
uint8_t efuse_cur_ctrl(void) {
    uint8_t  status = 0;        /* bit n = PDB_DAC_t n failed */
    uint16_t pdn    = 0;        /* bit n = VOUTn stays powered down */

    dac_lock();
    for (uint32_t i = 0; i < PDB_NUM_DAC; i++) {
        uint8_t  reg         = DAC_CMD_DAC_DATA(dac_vout_map[i]);
        uint16_t desired_cur = DAC_DATA(pdb_settings.params.limit[i]);
        uint16_t actual_cur  = 0;

        if (dac_write(reg, desired_cur) != HAL_OK ||
            dac_read(reg, &actual_cur)  != HAL_OK ||
            (actual_cur & DAC_DATA_Msk) != desired_cur) {
            status |= (uint8_t)(1U << i);
            pdn    |= (uint16_t)(1U << dac_vout_map[i]);
        }
    }
    HAL_StatusTypeDef st = dac_write(DAC_CMD_DEVICE_CONFIG, pdn);
    dac_unlock();

    return (st == HAL_OK) ? status : 0xFFU;
}

/**********************************************************************************
 * dac_vout
 * dac_probe
 * dac_read_reg
 * dac_set_vout
 *
 * Function:
 *      Raw DAC53608 access for bench bring-up (hw_test.c), all take the DAC mutex.
 *      dac_vout:     pin (0-7 = VOUTA-VOUTH) behind a PDB_DAC_t limit
 *      dac_probe:    1 = something ACKs at the DAC's I2C address
 *      dac_read_reg: one raw 16-bit register (0x01 config, 0x02 status/ID, 0x08-0x0F data)
 *      dac_set_vout: code to one pin, bypassing dac_vout_map and pdb_settings, read
 *                    back and powered up. efuse_cur_ctrl() puts the real limits back.
 *
 * Returns:
 *      dac_read_reg / dac_set_vout: 0 = ok, -1 = bad args, -2 = I2C failed,
 *      -3 = read-back didn't match (dac_set_vout, *readback holds what came back)
 **********************************************************************************/
uint8_t dac_vout(PDB_DAC_t ch) {
    return ((uint32_t)ch < PDB_NUM_DAC) ? dac_vout_map[ch] : 0xFFU;
}

/* *other: when the DAC is silent, the first 7-bit address that ACKs (wrong A0 strap?),
 * 0 = nothing on the bus, 0xFF = bus stuck (SDA/SCL held low, missing pull-ups).
 * Every DACx3608 also ACKs the broadcast address 0x47, which sorts before its own, so
 * the scan steps past it. 0x47 = only the broadcast ACKs: a DAC is alive but answers
 * at none of 0x48-0x4B (A0 floating?) */
uint8_t dac_probe(uint8_t *other) {
    dac_lock();
    uint8_t ok = HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(dac_addr << 1), 2, I2C_TIMEOUT_MS) == HAL_OK;
    *other = 0;
    for (uint8_t a = 0x08U; !ok && a < 0x78U; a++) {
        HAL_StatusTypeDef st = HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(a << 1), 1, 2);
        if (st == HAL_BUSY) { *other = 0xFFU; break; }
        if (st != HAL_OK)   continue;
        *other = a;
        if (a != DAC_ADDR_BRDCAST) break;
    }
    dac_unlock();
    return ok;
}

int dac_read_reg(uint8_t reg, uint16_t *val) {
    dac_lock();
    HAL_StatusTypeDef st = dac_read(reg, val);
    dac_unlock();
    return (st == HAL_OK) ? 0 : -2;
}

/* 1 = STATUS/TRIGGER holds the DAC53608 device ID. *status = the raw register */
uint8_t dac_check_id(uint16_t *status) {
    if (dac_read_reg(DAC_CMD_STATUS_TRIGGER, status) != 0) {
        return 0;
    }
    return ((*status & DAC_DEVICE_ID_Msk) >> DAC_DEVICE_ID_Pos) == DAC_DEVICE_ID_53608;
}

int dac_set_vout(uint8_t vout, uint16_t code, uint16_t *readback) {
    if (vout >= PDB_NUM_DAC || code > DAC_DATA_MAX) {
        return -1;
    }
    uint8_t  reg = DAC_CMD_DAC_DATA(vout);
    uint16_t got = 0, cfg = 0;
    int      rc  = 0;

    dac_lock();
    if (dac_write(reg, DAC_DATA(code)) != HAL_OK || dac_read(reg, &got) != HAL_OK) {
        rc = -2;
    } else if (dac_read(DAC_CMD_DEVICE_CONFIG, &cfg) != HAL_OK
            || dac_write(DAC_CMD_DEVICE_CONFIG, (uint16_t)(cfg & ~DAC_CFG_PDN(vout))) != HAL_OK) {
        rc = -2;
    } else if ((got & DAC_DATA_Msk) != DAC_DATA(code)) {
        rc = -3;
    }
    dac_unlock();

    if (readback != NULL) {
        *readback = (uint16_t)((got & DAC_DATA_Msk) >> DAC_DATA_Pos);
    }
    return rc;
}

/**********************************************************************************
 * dac_write
 *
 * Function:
 *      Data structure:
 *      | B22-B16 CMD byte | B15-B12 NULL | B11-B2 Data| B1-B0 NULL|
 *      Data is MSB left aligned
 **********************************************************************************/
static HAL_StatusTypeDef dac_write(uint8_t reg, uint16_t val) {
    uint8_t buf[2] = { (uint8_t)(val >> 8), (uint8_t)val };          /* MSB first */
    return HAL_I2C_Mem_Write(&hi2c1, (uint16_t)(dac_addr << 1), reg, I2C_MEMADD_SIZE_8BIT,
                             buf, 2, I2C_TIMEOUT_MS);
}

/**********************************************************************************
 * HAL_StatusTypeDef dac_read
 *
 * Function:
 *      Data structure:
 *      | B22-B16 CMD byte | B15-B12 NULL | B11-B2 Data| B1-B0 NULL|
 *      Data is MSB left aligned
 **********************************************************************************/
static HAL_StatusTypeDef dac_read(uint8_t reg, uint16_t *val) {
    uint8_t buf[2] = { 0 };
    HAL_StatusTypeDef st = HAL_I2C_Mem_Read(&hi2c1, (uint16_t)(dac_addr << 1), reg, I2C_MEMADD_SIZE_8BIT,
                                            buf, 2, I2C_TIMEOUT_MS);
    *val = (uint16_t)((buf[0] << 8) | buf[1]);
    return st;
}

/**********************************************************************************
 * lamp_check_on
 * lamp_check_off
 *
 * Function:
 *      Turn on lampcheck and start timer for 3 seconds
 *      Turn off lampcheck, called from lamp_check_off_cb
 **********************************************************************************/
void lamp_check_on() {
    GPIOC->BSRR = GPIO_BSRR_BS9;    /* on  */
    xTimerStart(lamp_check_timer, 0);
}

void lamp_check_off() {
    GPIOC->BSRR = GPIO_BSRR_BR9;    /* off */
}

// /**********************************************************************************
//  * cur_ma_to_dac_code
//  *
//  * Function:
//  **********************************************************************************/
// static uint16_t cur_to_count(float mA) {
//     float c = CUR_MA_TO_DAC_COUNTS(mA) + 0.5f;     /* round */
//     if (c < 0.0f || c > (float)DAC_DATA_MAX) {
//         return 0xFFFFU;
//     }
//     return (uint16_t)c;
// }
