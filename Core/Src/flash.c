/**********************************************************************************
 * flash.c
 *
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 11/6/26
 *
 * Version: 0.3 v68
 *
 * Function:
 **********************************************************************************/
#include <stdint.h>
#include <stddef.h>     /* offsetof */
#include <string.h>     /* memcpy, memcmp */
#include "FreeRTOS.h"
#include "task.h"
#include "stm32h5xx_hal.h"
#include "flash.h"
#include "flash_defaults.h"
#include "sys_params.h"
#include "pdb_parampipe.c"
#include "canDefinitions.h"

#define SETTINGS_FORCE_DEFAULTS /* FORCES DEFAULTS TO LOAD TODO: Remove when done debugging */

#define SETTINGS_ADDR    0x0807E000u   /* bank 2, sector 31 */
#define SETTINGS_SECTOR  31u           /* sector number inside bank 2 */

/* Fan PWM frequency default (Hz), matches pwm.c FAN_PWM_FREQ. Move to flash_defaults.h */
#ifndef DEFAULT_FAN_PWM_FREQ
#define DEFAULT_FAN_PWM_FREQ    1000U
#endif

PDB_SETTINGS_t pdb_settings;           /* Flash Params */
TaskHandle_t flash_task_handle;


/* Could enable a CRC in stm32 */
static uint32_t crc32(const void *p, uint32_t len) {
    const uint8_t *b = p;
    uint32_t c = 0xFFFFFFFFu;
    while (len--) {
        c ^= *b++;
        for (int i = 0; i < 8; i++) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u));
    }
    return ~c;
}

#define SETTINGS_CRC(s) crc32((s), offsetof(PDB_SETTINGS_t, crc))

/**********************************************************************************
 * default_settings 
 *
 * Function:
 *      Retrieve a default flash struct for reference.
 **********************************************************************************/
static const PDB_SETTINGS_t default_settings = {
    .magic   = SETTINGS_MAGIC,
    .version = SETTINGS_VERSION,
    .params  = {
        .limit = {
            [PDB_DAC_12VOUT] = DEFAULT_12V_LIMIT,
            [PDB_DAC_5AVOUT] = DEFAULT_5V_LIMIT,
            [PDB_DAC_CH1]    = DEFAULT_CH1_LIMIT,
            [PDB_DAC_CH2]    = DEFAULT_CH2_LIMIT,
            [PDB_DAC_CH3]    = DEFAULT_CH3_LIMIT,
            [PDB_DAC_CH4]    = DEFAULT_CH4_LIMIT,
            [PDB_DAC_CH5]    = DEFAULT_CH5_LIMIT,
            [PDB_DAC_CH6]    = DEFAULT_CH6_LIMIT,
        },
        .delay_ms = {
            [PDB_CH1_CTRL]    = DEFAULT_CH1_DELAY,
            [PDB_CH2_CTRL]    = DEFAULT_CH2_DELAY,
            [PDB_CH3_CTRL]    = DEFAULT_CH3_DELAY,
            [PDB_CH4_CTRL]    = DEFAULT_CH4_DELAY,
            [PDB_CH5_CTRL]    = DEFAULT_CH5_DELAY,
            [PDB_CH6_CTRL]    = DEFAULT_CH6_DELAY,
            [PDB_CH7_CTRL]    = DEFAULT_CH7_DELAY,
            [PDB_CH8_CTRL]    = DEFAULT_CH8_DELAY,
            [PDB_CHARGE_CTRL] = CH_CFG_DELAY_NONE,     /* not a param, lv_charge.c owns it */
        },
        .controllable = {
            [PDB_CH1_CTRL]    = DEFAULT_CH1_CTRL,
            [PDB_CH2_CTRL]    = DEFAULT_CH2_CTRL,
            [PDB_CH3_CTRL]    = DEFAULT_CH3_CTRL,
            [PDB_CH4_CTRL]    = DEFAULT_CH4_CTRL,
            [PDB_CH5_CTRL]    = DEFAULT_CH5_CTRL,
            [PDB_CH6_CTRL]    = DEFAULT_CH6_CTRL,
            [PDB_CH7_CTRL]    = DEFAULT_CH7_CTRL,
            [PDB_CH8_CTRL]    = DEFAULT_CH8_CTRL,
            [PDB_CHARGE_CTRL] = DEFAULT_CHARGE_CTRL,
        },
        .logged = {
            [PDB_CH1_CTRL]    = DEFAULT_CH1_LOG,
            [PDB_CH2_CTRL]    = DEFAULT_CH2_LOG,
            [PDB_CH3_CTRL]    = DEFAULT_CH3_LOG,
            [PDB_CH4_CTRL]    = DEFAULT_CH4_LOG,
            [PDB_CH5_CTRL]    = DEFAULT_CH5_LOG,
            [PDB_CH6_CTRL]    = DEFAULT_CH6_LOG,
            [PDB_CH7_CTRL]    = DEFAULT_CH7_LOG,
            [PDB_CH8_CTRL]    = DEFAULT_CH8_LOG,
            [PDB_CHARGE_CTRL] = DEFAULT_CHARGE_LOG,
        },
        .lamp_check = {
            [PDB_CH1_CTRL]    = DEFAULT_CH1_LAMP,
            [PDB_CH2_CTRL]    = DEFAULT_CH2_LAMP,
            [PDB_CH3_CTRL]    = DEFAULT_CH3_LAMP,
            [PDB_CH4_CTRL]    = DEFAULT_CH4_LAMP,
            [PDB_CH5_CTRL]    = DEFAULT_CH5_LAMP,
            [PDB_CH6_CTRL]    = DEFAULT_CH6_LAMP,
            [PDB_CH7_CTRL]    = DEFAULT_CH7_LAMP,
            [PDB_CH8_CTRL]    = DEFAULT_CH8_LAMP,
            [PDB_CHARGE_CTRL] = 0U,                    /* not a param */
        },
        .lv_thresh_high = DEFAULT_LV_THRESH_HIGH,
        .lv_thresh_low  = DEFAULT_LV_THRESH_LOW,
        .fan_pwm_duty   = DEFAULT_FAN_PWM,
        .pump_pwm_duty  = DEFAULT_PUMP_PWM,
        .fan_pwm_freq   = DEFAULT_FAN_PWM_FREQ,
        .adc_sample_us  = DEFAULT_ADC_SAMPLE_US,
        .adc_oversample = DEFAULT_ADC_OVERSAMPLE,
        .adc_prescaler  = DEFAULT_ADC_PRESCALER,
    },
};

/**********************************************************************************
 * settings_bind
 *
 * Function:
 *      Points every ParamPipe_* pointer (definitions/outputs/pdb_parampipe.c) at its
 *      field in pdb_settings.params, so parampipe_getvalue()/parampipe_setvalue()
 *      read and write the copy settings_save() puts in flash. The addresses never
 *      change, so once at boot is enough. Must run before any param CAN message.
 *      A param added to pdb.csv needs a field in PDB_PARAMS_t and a line here.
 **********************************************************************************/
static void settings_bind(void) {
    PDB_PARAMS_t *p = &pdb_settings.params;

    /* Current limits, DAC codes */
    ParamPipe_CH1_LIMIT = &p->limit[PDB_DAC_CH1];
    ParamPipe_CH2_LIMIT = &p->limit[PDB_DAC_CH2];
    ParamPipe_CH3_LIMIT = &p->limit[PDB_DAC_CH3];
    ParamPipe_CH4_LIMIT = &p->limit[PDB_DAC_CH4];
    ParamPipe_CH5_LIMIT = &p->limit[PDB_DAC_CH5];
    ParamPipe_CH6_LIMIT = &p->limit[PDB_DAC_CH6];
    ParamPipe_12V_LIMIT = &p->limit[PDB_DAC_12VOUT];
    ParamPipe_5V_LIMIT  = &p->limit[PDB_DAC_5AVOUT];

    /* Startup delays */
    ParamPipe_CH1_DELAY = &p->delay_ms[PDB_CH1_CTRL];
    ParamPipe_CH2_DELAY = &p->delay_ms[PDB_CH2_CTRL];
    ParamPipe_CH3_DELAY = &p->delay_ms[PDB_CH3_CTRL];
    ParamPipe_CH4_DELAY = &p->delay_ms[PDB_CH4_CTRL];
    ParamPipe_CH5_DELAY = &p->delay_ms[PDB_CH5_CTRL];
    ParamPipe_CH6_DELAY = &p->delay_ms[PDB_CH6_CTRL];
    ParamPipe_CH7_DELAY = &p->delay_ms[PDB_CH7_CTRL];
    ParamPipe_CH8_DELAY = &p->delay_ms[PDB_CH8_CTRL];

    /* Controllable */
    ParamPipe_CH1_CTRL    = &p->controllable[PDB_CH1_CTRL];
    ParamPipe_CH2_CTRL    = &p->controllable[PDB_CH2_CTRL];
    ParamPipe_CH3_CTRL    = &p->controllable[PDB_CH3_CTRL];
    ParamPipe_CH4_CTRL    = &p->controllable[PDB_CH4_CTRL];
    ParamPipe_CH5_CTRL    = &p->controllable[PDB_CH5_CTRL];
    ParamPipe_CH6_CTRL    = &p->controllable[PDB_CH6_CTRL];
    ParamPipe_CH7_CTRL    = &p->controllable[PDB_CH7_CTRL];
    ParamPipe_CH8_CTRL    = &p->controllable[PDB_CH8_CTRL];
    ParamPipe_CHARGE_CTRL = &p->controllable[PDB_CHARGE_CTRL];

    /* Logged */
    ParamPipe_CH1_LOGGED    = &p->logged[PDB_CH1_CTRL];
    ParamPipe_CH2_LOGGED    = &p->logged[PDB_CH2_CTRL];
    ParamPipe_CH3_LOGGED    = &p->logged[PDB_CH3_CTRL];
    ParamPipe_CH4_LOGGED    = &p->logged[PDB_CH4_CTRL];
    ParamPipe_CH5_LOGGED    = &p->logged[PDB_CH5_CTRL];
    ParamPipe_CH6_LOGGED    = &p->logged[PDB_CH6_CTRL];
    ParamPipe_CH7_LOGGED    = &p->logged[PDB_CH7_CTRL];
    ParamPipe_CH8_LOGGED    = &p->logged[PDB_CH8_CTRL];
    ParamPipe_CHARGE_LOGGED = &p->logged[PDB_CHARGE_CTRL];

    /* Lamp check */
    ParamPipe_CH1_LAMP_CHECK = &p->lamp_check[PDB_CH1_CTRL];
    ParamPipe_CH2_LAMP_CHECK = &p->lamp_check[PDB_CH2_CTRL];
    ParamPipe_CH3_LAMP_CHECK = &p->lamp_check[PDB_CH3_CTRL];
    ParamPipe_CH4_LAMP_CHECK = &p->lamp_check[PDB_CH4_CTRL];
    ParamPipe_CH5_LAMP_CHECK = &p->lamp_check[PDB_CH5_CTRL];
    ParamPipe_CH6_LAMP_CHECK = &p->lamp_check[PDB_CH6_CTRL];
    ParamPipe_CH7_LAMP_CHECK = &p->lamp_check[PDB_CH7_CTRL];
    ParamPipe_CH8_LAMP_CHECK = &p->lamp_check[PDB_CH8_CTRL];

    /* LV charge window */
    ParamPipe_LV_THRESH_HIGH = &p->lv_thresh_high;
    ParamPipe_LV_THRESH_LOW  = &p->lv_thresh_low;

    /* PWM */
    ParamPipe_FAN_PWM      = &p->fan_pwm_duty;
    ParamPipe_PUMP_PWM     = &p->pump_pwm_duty;
    ParamPipe_FAN_FREQ_PWM = &p->fan_pwm_freq;

    /* ADC */
    ParamPipe_ADC_SAMPLE_US  = &p->adc_sample_us;
    ParamPipe_ADC_OVERSAMPLE = &p->adc_oversample;
    ParamPipe_ADC_PRESCALER  = &p->adc_prescaler;
}

/**********************************************************************************
 * settings_reset_defaults
 *
 * Function:
 *      pdb_settings back to flash_defaults.h. RAM only,
 *      settings_save() saves them to flash.
 **********************************************************************************/
void settings_reset_defaults(void) {
    memcpy(&pdb_settings, &default_settings, sizeof pdb_settings);
}

/**********************************************************************************
 * settings_load
 *
 * Function:
 *      Points the ParamPipe_* pointers at pdb_settings, then copies flash into
 *      pdb_settings if magic, version and CRC all check out, otherwise defaults
 *      (blank, corrupt or old layout).
 **********************************************************************************/
void settings_load(void) {
    const PDB_SETTINGS_t *f = (const PDB_SETTINGS_t *)SETTINGS_ADDR;

    settings_bind();

	#ifndef SETTINGS_FORCE_DEFAULTS
		if (f->magic == SETTINGS_MAGIC
			&& f->version == SETTINGS_VERSION
			&& f->crc == SETTINGS_CRC(f)) {
			memcpy(&pdb_settings, f, sizeof pdb_settings);
			return;
		}
	#endif
		settings_reset_defaults();
}


/**********************************************************************************
 * settings_save
 *
 * Function:
 *      Snapshots pdb_settings, stamps magic, version and CRC on the snapshot, erases
 *      bank 2 sector 31, programs it 16 bytes (one quad-word) at a time and reads it
 *      back. Everything after the copy uses the snapshot, so a CAN param write that
 *      lands mid-save can't leave flash with a CRC for different data. That write
 *      just isn't in this save, it goes in the next one.
 *      Code runs from bank 1 so the CPU doesn't stall, but the erase takes ms:
 *      call from a task, never an ISR or the CAN callback.
 *
 * Returns:
 *      0 = ok, -1 = erase failed, -2 = program failed, -3 = read-back mismatch
 **********************************************************************************/
int settings_save(void) {
    static PDB_SETTINGS_t temp;
    FLASH_EraseInitTypeDef erase = {
        .TypeErase = FLASH_TYPEERASE_SECTORS,
        .Banks     = FLASH_BANK_2,
        .Sector    = SETTINGS_SECTOR,
        .NbSectors = 1,
    };
    uint32_t bad_sector = 0;
    int rc = 0;

    /* prevents anything from interrupting */
    taskENTER_CRITICAL();
    memcpy(&temp, &pdb_settings, sizeof temp);
    taskEXIT_CRITICAL();

    temp.magic   = SETTINGS_MAGIC;
    temp.version = SETTINGS_VERSION;
    temp.crc     = SETTINGS_CRC(&temp);

    HAL_FLASH_Unlock();
    if (HAL_FLASHEx_Erase(&erase, &bad_sector) != HAL_OK) {
        rc = -1;
    } else {
        for (uint32_t off = 0; off < sizeof(PDB_SETTINGS_t); off += 16U) {
            if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD, SETTINGS_ADDR + off,
                                  (uint32_t)((const uint8_t *)&temp + off)) != HAL_OK) {
                rc = -2;
                break;
            }
        }
    }
    HAL_FLASH_Lock();

    if (rc == 0 && memcmp((const void *)SETTINGS_ADDR, &temp, sizeof temp) != 0) {
        rc = -3;
    }
    return rc;
}

/**********************************************************************************
 * settings_get
 *
 * Function:
 *      Looks up one parameter by CAN param ID (PARAMPIPE_*_ID, definitions/nodes/pdb.csv)
 *      and returns its value from pdb_settings. ID 0xFFFF returns the parampipe
 *      table version (VERSION_NUMBER).
 *
 * Returns:
 *      0 = *value filled, -1 = unknown ID. *value is untouched on -1.
 **********************************************************************************/
int settings_get(uint16_t id, uint32_t *value) {
    int v = parampipe_getvalue(id);
    if (v == -1) {
        return -1;
    }
    *value = (uint32_t)v;
    return 0;
}

/**********************************************************************************
 * settings_set
 *
 * Function:
 *      Writes one parameter in pdb_settings by CAN param ID. parampipe_setvalue()
 *      drops values outside the CSV min/max. RAM only: settings_save() puts it in
 *      flash. Settings only read at init (DAC limits: efuse_cur_ctrl(), PWM, ADC)
 *      need re-applying.
 *
 * Returns:
 *      0 = ok, -1 = unknown ID or the read-only version ID
 **********************************************************************************/
int settings_set(uint16_t id, uint32_t value) {
    if (id == 0xFFFFU || parampipe_getvalue(id) == -1) {
        return -1;
    }
    parampipe_setvalue(id, (int)value);
    return 0;
}

/***************************** FreeRTOS *****************************************/

/*******************************************************************************
 * FLASH_Save_Task
 * 
 * Function:
 *      Writes RAM to flash on wakeup.
 *******************************************************************************/
void FLASH_Save_Task(void* params) {
    (void)params;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);    /* save request */
        vTaskDelay(pdMS_TO_TICKS(100)); /* wait some time*/
        ulTaskNotifyTake(pdTRUE, 0);  /* kill any other request*/
        int status = settings_save();

        if (status != 0) {
            //TODO: send can error message
            //CAN_sendmessage(FDCAN2,  Flash error,  sizeof status, (uint8_t *)&lo);
        }
    }

}