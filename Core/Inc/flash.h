/**********************************************************************************
 * flash.h
 *
 * Author:  WWU FSAE
 *          Jackson Newman
 *
 * Last Uptdated: 11/6/26
 *
 * Version: 0.3 v68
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
#define SETTINGS_VERSION        7u         /* bump on ANY change to PDB_SETTINGS_t */

#define CH_CFG_DELAY_NONE       0xFFFFU

/*************************** Flash/Settings ***********************************************/
/**********************************************************************************
 * PDB_PARAMS_t, system parameters
 * PDB_SETTINGS_t, what sits in flash
 *
 * magic:             SETTINGS_MAGIC
 * version:           SETTINGS_VERSION
 * crc:               CRC32 of everything before it. Keep last
 **********************************************************************************/
typedef struct {
    uint16_t limit[PDB_NUM_DAC];            /* PDB_DAC_t: 12V, 5V, CH1-CH6 (0x80, 0x81, 0x00-0x05) */
    uint16_t delay_ms[PDB_NUM_CTRL];        /* 0x10-0x17, charge slot unused */
    uint16_t lv_thresh_high;                /* 0x50, mV */
    uint16_t lv_thresh_low;                 /* 0x51, mV */
    uint16_t fan_pwm_duty;                  /* 0x60 */
    uint16_t pump_pwm_duty;                 /* 0x61 */
    uint16_t fan_pwm_freq;                  /* 0x62 */
    uint16_t adc_oversample;                /* 0x71 */
    uint32_t adc_sample_us;                 /* 0x70 */
    uint8_t  controllable[PDB_NUM_CTRL];    /* 0x20-0x28 */
    uint8_t  logged[PDB_NUM_CTRL];          /* 0x30-0x38 */
    uint8_t  lamp_check[PDB_NUM_CTRL];      /* 0x40-0x47, charge slot unused */
    uint8_t  adc_prescaler;                 /* 0x72 */
} PDB_PARAMS_t;

typedef struct __attribute__((aligned(16))) {
    uint32_t     magic;
    uint32_t     version;
    PDB_PARAMS_t params;
    uint32_t     crc;                       /* keep last */
} PDB_SETTINGS_t;
_Static_assert(sizeof(PDB_SETTINGS_t) % 16U == 0U, "flash programs 16 bytes at a time");

extern PDB_SETTINGS_t pdb_settings;
extern TaskHandle_t flash_task_handle;

/**************************** Function Prototypes ******************************/
void settings_load(void);
void settings_reset_defaults(void);
int  settings_save(void);
int settings_get(uint16_t id, uint32_t *value);   /* 0 = ok, -1 = unknown ID */
int settings_set(uint16_t id, uint32_t value);    /* 0 = ok, -1 = unknown ID */void FLASH_Save_Task(void* params);

#endif