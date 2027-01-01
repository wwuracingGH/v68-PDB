/**********************************************************************************
 * lv_charge.c
 *
 * Author:  WWU FSAE
 *          Jackson Newman
 *
 * Last Uptdated: 12/13/26
 *
 * Version: 0.1 v68
 *
 * Function:
 *      Allows the LV battery to charge if 14-14.6V is present on its terminals
 **********************************************************************************/
#include "lv_charge.h"
#include "stm32h5xx.h"      /* __get_PRIMASK / __disable_irq */
#include "main.h"
#include "sys_params.h"
#include "channel_control.h"
#include "control.h"
#include "flash.h"
#include "flash_defaults.h"
#include "adc_dma.h"
#include "FreeRTOS.h"
#include "task.h"

/* ignore the bus current check this long after charging starts */
volatile Charge_State_t lv_charge_state;
TaskHandle_t lv_charge_task_handle;

#define CHARGE_CUR_SETTLE_MS 100U
uint16_t thresh_high;
uint16_t thresh_low;


/* State Machine for lv_charge */
/* Called from LV_Charge_Task, Current_Log_Task and ADC2_IRQHandler */
void switch_lv_charge_state(Charge_State_t next_state) {
    /* Read + swap atomically: the ISR and Current_Log_Task can both end charging,
     * only the first one sees prev == charging and asks for the restart */
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    Charge_State_t prev = lv_charge_state;
    lv_charge_state = next_state;
    __set_PRIMASK(primask);

    switch (next_state) {
        case idle:
            lv_charge_off();
            adc2_awd_set(0,thresh_low);
            PDB_state.charging = 0;     /* before the restart, or PDB_STARTUP stops at the first channel */
            if (prev == charging) {
                PDB_charge_ended();     /* PDB_CTRL_Task runs the startup, never here (may be an ISR) */
            }
            break;
        case charging:
            /* Channels off BEFORE the charge path closes */
            PDB_state.charging = 1;     /* first, so a running PDB_STARTUP stops turning channels on */
            PDB_state_change(PDB_STATE_IDLE, NULL_SHUTDOWN);
            adc2_awd_set(adc_read(ADC_BUS_VOLT)-20, thresh_high);	 /* set the thresh to the current Battery V -120mV */
            lv_charge_on();

            break;
    }
}

/**********************************************************************************
 * lv_charge_init
 * lv_charge_on
 * lv_charge_off
 * 
 * Function:
 *      Set new thresholds stored in RAM
 *      Turn on lv charging // TODO: not modular could change later
 *      Turn off lv charging
 **********************************************************************************/
void lv_charge_init() {
    thresh_high = (uint16_t)LV_MV_TO_COUNTS(pdb_settings.params.lv_thresh_high);   /* mV -> ADC2 counts */
    thresh_low  = (uint16_t)LV_MV_TO_COUNTS(pdb_settings.params.lv_thresh_low);
    // reset AWD and ADC2 maybe
}
void lv_charge_on() {
    PDB_CHANNEL_CTRL_REQ(PDB_CHARGE_CTRL, 1);
}

void lv_charge_off() {
    PDB_CHANNEL_CTRL_REQ(PDB_CHARGE_CTRL, 0);
}

/* Change default values to values stored  in ram */
void lv_charge_settle(uint16_t settle_ms) {
    vTaskDelay(pdMS_TO_TICKS(settle_ms));

    while (lv_charge_state == charging) {
        uint16_t BUS_CUR = adc_read(ADC_BUS_CUR);
        if (BUS_CUR > DEFAULT_BUS_CUR_CHARGE_LIMIT_LOW) {
            switch_lv_charge_state(idle);
            adc2_awd_arm();

            /*TODO: Say charged CAN but you actually cant tell ):*/
        } else if (BUS_CUR < DEFAULT_BUS_CUR_CHARGE_LIMIT_HIGH) {
            switch_lv_charge_state(idle);
            adc2_awd_arm();
            /*TODO: Say OVercurretn charge*/
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
/**********************************************************************************
 * LV_Charge_Task
 *
 * Function:
 *      Start at idle AWD set to [0,14]
 *      wait forever, wakes when Charge_Volt > 14V            switch_lv_charge_state(idle);

            adc2_awd_arm();
 *      start counting, if successfully within threshold 14-14.6V begin charging
 *      Set AWD to trigger if it breaks charging threshold, disable charging and
 *      start again.
 * 
 *      Note: should probalby read the ADC again here for fresh data
 *      TODO: if init updates then the AWD still has old values, find a way to
 *          restart them.
 **********************************************************************************/
void LV_Charge_Task(void *params) {
    (void)params;

    uint32_t   v;
    uint8_t    counting = 0;
    TickType_t start    = 0;
    lv_charge_init();
    switch_lv_charge_state(idle);
    adc2_awd_arm();

    for (;;) {
        TickType_t timeout = counting ? pdMS_TO_TICKS(100) : portMAX_DELAY;
        if (xTaskNotifyWait(0, 0, &v, timeout) == pdFALSE) {
            counting = 0;
            continue;
        }

        if (lv_charge_state == idle) {
            if (!counting) {
                counting = 1;
                start = xTaskGetTickCount();
            }
            if (xTaskGetTickCount() - start >= pdMS_TO_TICKS(1000)) {
                if (v <= thresh_high) {
                    counting = 0;
                    switch_lv_charge_state(charging);
                    adc2_awd_arm();
                    lv_charge_settle(CHARGE_CUR_SETTLE_MS); /* Wait for the current to rise */
                    continue;
                } else {
                    counting = 0;
                }
            }
            vTaskDelay(pdMS_TO_TICKS(10));
            adc2_awd_arm();
        }
    }
}
