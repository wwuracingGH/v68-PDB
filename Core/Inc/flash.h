/**********************************************************************************
 * flash.h
 *
 * Author:  WWU FSAE
 *          Jackson Newman
 *
 * Last Uptdated: 11/6/26
 *
 * Version: 0.2 v68
 *
 * Function:
 * 
 **********************************************************************************/
#ifndef FLASH_H
#define FLASH_H

#include <stdint.h>
#include "sys_params.h"
#include "channel_control.h"        /* PDB_CTRL_t, PDB_NUM_CTRL, PDB_NUM_OUTPUTS */

#define SETTINGS_MAGIC          0xDEADAF00u
#define SETTINGS_VERSION        4u         /* bump on ANY change to PDB_SETTINGS_t */

/***************************** Flash Param IDs ************************************/
/**********************************************************************************
 * Parameter IDs for CAN PARAM_CHANGE / PARAM_REQUEST (same message format as the VCU)
 *
 * Channel IDs: high nibble = field, low nibble = PDB_CTRL_t index (CH1 = 0 ... CHARGE = 8)
 *   0x0n cur limit     DAC code 0-1023, 0 = highest limit
 *   0x1n startup delay ms after PDB_STARTUP begins, CH_CFG_DELAY_NONE = never
 *   0x2n controllable  0/1
 *   0x3n logged        0/1
 *   0x4n lamp check    0/1, PDB_STARTUP runs the lamp check when it turns this channel on
 * Charge slot (n = 8): lv_charge.c owns it, limit, delay and lamp check are unused
 * CH0 12V/5V limits are not channel IDs, they use 0x80/0x81 (RAIL_LIMITS)
 * magic, version and crc are not params
 **********************************************************************************/
#define FLASH_PARAMID_CH_INDEX(id)      ((id) & 0x0FU)      /* -> PDB_CTRL_t */
#define FLASH_PARAMID_CH_FIELD(id)      ((id) & 0xF0U)      /* -> FLASH_PARAMID_*_BASE */

#define FLASH_PARAMID_LIMIT_BASE        0x00U
#define FLASH_PARAMID_CH1_LIMIT         0x00U
#define FLASH_PARAMID_CH2_LIMIT         0x01U
#define FLASH_PARAMID_CH3_LIMIT         0x02U
#define FLASH_PARAMID_CH4_LIMIT         0x03U
#define FLASH_PARAMID_CH5_LIMIT         0x04U
#define FLASH_PARAMID_CH6_LIMIT         0x05U
// #define FLASH_PARAMID_CH7_LIMIT         0x06U    No limits currently
// #define FLASH_PARAMID_CH8_LIMIT         0x07U
#define FLASH_PARAMID_CHARGE_LIMIT      0x08U


#define FLASH_PARAMID_DELAY_BASE        0x10U
#define FLASH_PARAMID_CH1_DELAY         0x10U
#define FLASH_PARAMID_CH2_DELAY         0x11U
#define FLASH_PARAMID_CH3_DELAY         0x12U
#define FLASH_PARAMID_CH4_DELAY         0x13U
#define FLASH_PARAMID_CH5_DELAY         0x14U
#define FLASH_PARAMID_CH6_DELAY         0x15U
#define FLASH_PARAMID_CH7_DELAY         0x16U
#define FLASH_PARAMID_CH8_DELAY         0x17U
#define FLASH_PARAMID_CHARGE_DELAY      0x18U

#define FLASH_PARAMID_CTRL_BASE         0x20U
#define FLASH_PARAMID_CH1_CTRL          0x20U
#define FLASH_PARAMID_CH2_CTRL          0x21U
#define FLASH_PARAMID_CH3_CTRL          0x22U
#define FLASH_PARAMID_CH4_CTRL          0x23U
#define FLASH_PARAMID_CH5_CTRL          0x24U
#define FLASH_PARAMID_CH6_CTRL          0x25U
#define FLASH_PARAMID_CH7_CTRL          0x26U
#define FLASH_PARAMID_CH8_CTRL          0x27U
#define FLASH_PARAMID_CHARGE_CTRL       0x28U

#define FLASH_PARAMID_LOGGED_BASE       0x30U
#define FLASH_PARAMID_CH1_LOGGED        0x30U
#define FLASH_PARAMID_CH2_LOGGED        0x31U
#define FLASH_PARAMID_CH3_LOGGED        0x32U
#define FLASH_PARAMID_CH4_LOGGED        0x33U
#define FLASH_PARAMID_CH5_LOGGED        0x34U
#define FLASH_PARAMID_CH6_LOGGED        0x35U
#define FLASH_PARAMID_CH7_LOGGED        0x36U
#define FLASH_PARAMID_CH8_LOGGED        0x37U
#define FLASH_PARAMID_CHARGE_LOGGED     0x38U

#define FLASH_PARAMID_LAMP_CHECK_BASE   0x40U
#define FLASH_PARAMID_CH1_LAMP_CHECK    0x40U
#define FLASH_PARAMID_CH2_LAMP_CHECK    0x41U
#define FLASH_PARAMID_CH3_LAMP_CHECK    0x42U
#define FLASH_PARAMID_CH4_LAMP_CHECK    0x43U
#define FLASH_PARAMID_CH5_LAMP_CHECK    0x44U
#define FLASH_PARAMID_CH6_LAMP_CHECK    0x45U
#define FLASH_PARAMID_CH7_LAMP_CHECK    0x46U
#define FLASH_PARAMID_CH8_LAMP_CHECK    0x47U

/* LV charge window, ADC2 counts 0-4095 */
#define FLASH_PARAMID_LV_THRESH_HIGH    0x50U
#define FLASH_PARAMID_LV_THRESH_LOW     0x51U

/* PWM: duty cycles, fan frequency in Hz */
#define FLASH_PARAMID_FAN_PWM           0x60U
#define FLASH_PARAMID_PUMP_PWM          0x61U
#define FLASH_PARAMID_FAN_FREQ_PWM      0x62U

/* ADC */
#define FLASH_PARAMID_ADC_SAMPLE_US     0x70U
#define FLASH_PARAMID_ADC_OVERSAMPLE    0x71U
#define FLASH_PARAMID_ADC_PRESCALER     0x72U

/* CH0 rail current limits (RAIL_LIMITS), DAC code 0-1023, 0 = highest limit */
#define FLASH_PARAMID_12V_LIMIT         0x80U
#define FLASH_PARAMID_5V_LIMIT          0x81U

/****************************** Channel Config **********************************************/
/********************************************************************************************
 * Channel config word, one per PDB_CTRL_t (CH1-CH8 + LV charge)
 *
 * | B31-B29 spare| B28 lampcheck | B27 logged | B26 controllable | B25-B10 startup delay (ms) | B9-B0 cur limit |
 *
 * cur limit: raw DAC53608 code from the programmer. 0 = highest limit (~2.8 A), 1023 = lowest
 * delay:     ms after PDB_STARTUP begins, so the order comes from the delays.
 *            CH_CFG_DELAY_NONE = PDB_STARTUP never turns it on
 ********************************************************************************************/
#define CH_CFG_LIMIT_Pos        0U
#define CH_CFG_LIMIT_Msk        (0x3FFUL << CH_CFG_LIMIT_Pos)
#define CH_CFG_DELAY_Pos        10U
#define CH_CFG_DELAY_Msk        (0xFFFFUL << CH_CFG_DELAY_Pos)
#define CH_CFG_CTRL_Pos         26U
#define CH_CFG_CTRL             (1UL << CH_CFG_CTRL_Pos)
#define CH_CFG_LOGGED_Pos       27U
#define CH_CFG_LOGGED           (1UL << CH_CFG_LOGGED_Pos)
#define CH_CFG_LAMP_CHECK_Pos   28U
#define CH_CFG_LAMP_CHECK       (1UL <<CH_CFG_LAMP_CHECK_Pos)

#define CH_CFG_DELAY_NONE       0xFFFFU

/* Build a config word: CH_CFG(DAC code, delay ms, CH_CFG_CTRL | CH_CFG_LOGGED) */
#define CH_CFG(limit, delay_ms, flags) ((((uint32_t)(limit)    << CH_CFG_LIMIT_Pos) & CH_CFG_LIMIT_Msk) |\
                                        (((uint32_t)(delay_ms) << CH_CFG_DELAY_Pos) & CH_CFG_DELAY_Msk) |\
                                        (uint32_t)(flags))
/* Same 9 words by name or by PDB_CTRL_t index */
typedef union {
    struct {
        uint32_t PDB_CH1_CONFIG;
        uint32_t PDB_CH2_CONFIG;
        uint32_t PDB_CH3_CONFIG;
        uint32_t PDB_CH4_CONFIG;
        uint32_t PDB_CH5_CONFIG;
        uint32_t PDB_CH6_CONFIG;    /* Shutdown */
        uint32_t PDB_CH7_CONFIG;    /* NO DAC (Fans) */
        uint32_t PDB_CH8_CONFIG;    /* NO DAC (Pump) */
        uint32_t PDB_CHARGE_CONFIG;
    };
    uint32_t ch[PDB_NUM_CTRL];
} PDB_CONFIGS_t;
_Static_assert(sizeof(PDB_CONFIGS_t) == PDB_NUM_CTRL * sizeof(uint32_t), "PDB_CONFIGS_t must be 9 packed u32s");

/***********************Supply Rail Current Limits *****************************/
/* RAIL_LIMITS: | B31-B26 spare | B25-B16 5V DAC code | B15-B10 spare | B9-B0 12V DAC code | */
#define RAIL_12V_Pos            0U
#define RAIL_12V_Msk            (0x3FFUL << RAIL_12V_Pos)
#define RAIL_5V_Pos             16U
#define RAIL_5V_Msk             (0x3FFUL << RAIL_5V_Pos)
#define RAIL_LIMITS(v5, v12) ((((uint32_t)(v5)  << RAIL_5V_Pos)  & RAIL_5V_Msk) |\
                              (((uint32_t)(v12) << RAIL_12V_Pos) & RAIL_12V_Msk))

/****************************** ADC *******************************************/
/* LV_CHARGE_THRESHS: | B31-B24 spare | B23-B12 high | B11-B0 low |, ADC2 counts from the programmer */
#define LV_THRESH_LOW_Pos       0U
#define LV_THRESH_LOW_Msk       (0xFFFUL << LV_THRESH_LOW_Pos)
#define LV_THRESH_HIGH_Pos      12U
#define LV_THRESH_HIGH_Msk      (0xFFFUL << LV_THRESH_HIGH_Pos)
#define LV_THRESHS(high, low) ((((uint32_t)(high) << LV_THRESH_HIGH_Pos) & LV_THRESH_HIGH_Msk) |\
                              (((uint32_t)(low)  << LV_THRESH_LOW_Pos)  & LV_THRESH_LOW_Msk))

/* ADC settings */
typedef struct {
    uint32_t sample_us;
    uint16_t oversample_ratio;
    uint8_t  prescaler;
    uint8_t  reserved;
} PDB_ADC_SETTINGS_t;


/**************************** PWM **********************************************/
/* PWM_DUTY_CONFIG: | B31-B16 pump duty | B15-B0 fan duty | */
#define PWM_FAN_DUTY_Pos             0U
#define PWM_FAN_DUTY_Msk             (0xFFFFUL << PWM_FAN_DUTY_Pos)
#define PWM_PUMP_DUTY_Pos            16U
#define PWM_PUMP_DUTY_Msk            (0xFFFFUL << PWM_PUMP_DUTY_Pos)
#define PWM_DUTY_CFG(pump, fan) ((((uint32_t)(pump) << PWM_PUMP_DUTY_Pos) & PWM_PUMP_DUTY_Msk) |\
                                 (((uint32_t)(fan)  << PWM_FAN_DUTY_Pos)  & PWM_FAN_DUTY_Msk))

/*************************** Flash ********************************************/
/**********************************************************************************
 * PDB_SETTINGS_t, what sits in flash
 *
 * magic:             SETTINGS_MAGIC
 * version:           SETTINGS_VERSION
 * LV_CHARGE_THRESHS: | B23-B12 High V thresh | B11-B0 Low V thresh |
 * PWM_DUTY_CONFIG:   | B31-B16 PUMP duty | B15-B0 FAN duty |
 * PWM_FAN_FREQ:      fan PWM frequency in Hz, 16 bit (+ 16 bit spare)
 * RAIL_LIMITS:       | B25-B16 5V DAC code | B9-B0 12V DAC code |
 * channel_config:    one CH_CFG word per PDB_CTRL_t (CH1-CH6 limits live here)
 * crc:               CRC32 of everything before it. Keep last
 **********************************************************************************/
typedef struct __attribute__((aligned(16))) {
    uint32_t            magic;
    uint32_t            version;
    uint32_t            LV_CHARGE_THRESHS;
    uint32_t            PWM_DUTY_CONFIG;
    uint16_t            PWM_FAN_FREQ;
    uint16_t            PWM_SPARE;          /* padding to maintain 4byte alignment */
    uint32_t            RAIL_LIMITS;
    PDB_CONFIGS_t       channel_config;
    PDB_ADC_SETTINGS_t  adc;
    uint32_t            crc;
} PDB_SETTINGS_t;
_Static_assert(sizeof(PDB_SETTINGS_t) % 16U == 0U, "flash programs 16 bytes at a time");

/************************ Runtime Settings *************************************/
/* Unpacked copy of pdb_settings settings_decode() rebuilds it */
typedef struct {
    uint16_t limit[PDB_NUM_DAC];            /* DAC code per PDB_DAC_t: 12V, 5V, CH1-CH6 */
    uint16_t delay_ms[PDB_NUM_CTRL];        /* CH_CFG_DELAY_NONE = not started by PDB_STARTUP */
    uint8_t  controllable[PDB_NUM_CTRL];
    uint8_t  logged[PDB_NUM_CTRL];
    uint8_t  lamp_check[PDB_NUM_CTRL];
    uint16_t lv_thresh_high;
    uint16_t lv_thresh_low;
    uint16_t fan_pwm_duty;
    uint16_t fan_pwm_freq;  /* TODO maybe dont save the current Freq?*/
    uint16_t pump_pwm_duty;  /* TODO maybe dont save the current DUTY*/
} PDB_RUNTIME_t;

extern PDB_SETTINGS_t pdb_settings;
extern PDB_RUNTIME_t  pdb_rt;

/**************************** Function Prototypes ******************************/
void settings_load(void);           /* flash -> pdb_settings (defaults if bad) -> pdb_rt */
void settings_decode(void);         /* pdb_settings -> pdb_rt, call after changing pdb_settings */
void settings_reset_defaults(void);
int  settings_save(void);
int  settings_get(uint16_t id, uint32_t *value);   /* 0 = ok, -1 = unknown ID */

#endif