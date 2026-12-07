/**********************************************************************************
 * Project: Viking V68 PDB
 * 
 * main.c
 *
 * Author:  WWU FSAE 
 *          Jackson Newman
 *          Joey Florent
 *          Nicole Swierstra
 *
 * Last Uptdated: 12/2/26
 *
 * Version: 0.1 v68
 *
 * Function:
 * Grep "void ADC2_IRQHandler|switch_lv_charge_state\(idle\)|prev == charging|Charge_State_t prev|case PDB_STATE_INIT|PDB_STARTUP\(\);|pump_wakeup\(50\)|^void PDB_STARTUP|^void pump_wakeup|vTaskDelay\(" (in Core/Src)
17 lines of output
The bug isn't triggered right now. A second bug, the comparison that is always false, prevents it from running. It will appear as soon as you fix that comparison.

The call path
ADC2 watchdog interrupt fires while charging, at adc_dma.c:320. The handler calls switch_lv_charge_state(idle) at adc_dma.c:329. This code runs inside the ISR.
switch_lv_charge_state(idle) checks if (prev == charging) at lv_charge.c:45 and calls PDB_state_change(PDB_STATE_INIT, ...). It's still inside the ISR.
PDB_state_change, in the PDB_STATE_INIT case at control.c:74-78, calls:
PDB_STARTUP(), which calls vTaskDelay() at channel_control.c:281
pump_wakeup(50), which calls vTaskDelay() at pwm.c:128
vTaskDelay blocks the calling task, but an ISR isn't a task, so there is nothing to put to sleep. The result is undefined. At best the delays are skipped and every channel turns on at once, losing your startup sequencing and inrush protection. At worst it corrupts the scheduler or causes a HardFault. Either way, the interrupt would run for the length of the whole startup sequence.

Why it isn't happening now
At lv_charge.c:39, prev is set from PDB_state.charging, which is only ever 0 or 1. The enum value charging is 2 (idle=0, init=1, charging=2). So prev == charging is never true, and the restart branch never runs. That's the first bug: channels never come back on after charging ends. Changing it to if (prev) would fix the channels and immediately expose the ISR crash.

The other path
adc_dma.c:424 also calls switch_lv_charge_state(idle), from Current_Log_Task. That's a task, so it won't crash. But the whole startup sequence would then run inside the logging task, and current and status messages would stop for the length of all your channel delays.

The fix
Neither caller should run the restart itself. They should only notify PDB_CTRL_Task, which already owns startup and runs at the highest priority:

In switch_lv_charge_state(idle): turn charging off, reset the analog watchdog window, then post a "charge ended" event to PDB_CTRL_Task. Use xTaskNotifyFromISR from the ISR and xTaskNotify from the task.
In PDB_CTRL_Task: wait on both the param queue and that notification, and call PDB_state_change(PDB_STATE_INIT, ...) when it arrives.
This is the "one owner of state, others send it events" pattern from the Waterloo comparison. I can make the change if you want. It touches lv_charge.c, control.c and the CTRL task's wait loop.
 *    Current goals:
 *          Config
 *          lv_charge
 *          pwm
 *          channel control
 *          ADC logging
 *    Current tasks:
 *          lv_charge( charging stages )
 *          PDB_STARTUP(goes through each channel has a delay)
 *          shutdown log? or do we just send a message through can).
 *          CANRX
 *          Logging / super logging
 *          control/ change parameters, change flash (CRITICAL),
 *              Change what channel is super logging, change states, etc.
 **********************************************************************************/
#include <stdint.h>
#include "stm32h5xx.h"
#include "config.h"
#include "sys_params.h"
#include "main.h"
#include "delay.h"
#include "flash.h"
#include "lv_charge.h"
#include "pwm.h"
#include "shutdown_log.h"
#include "control.h"
#include "can.h"
#include "adc_dma.h"
#include "adr_led.h"
#include "uart.h"

#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"
#include "queue.h"
#include "semphr.h"

volatile PDB_STATE_t PDB_state;

void CAN_rxTask(void* params);
void Channel_Control_Task(void* params);
void Logging_Task(void* params);
void Shutdown_Log_Task(void* params);
void Current_Log_Task(void* params);
void PDB_CTRL_Task(void* params);
TimerHandle_t lamp_check_timer;
static void lamp_check_off_cb(TimerHandle_t t) {(void)t; lamp_check_off();}

int main(){
    sys_clk_init();     /* 250 MHz first. HAL_Init sizes the HAL tick from the clocks it sees */
    delay_init();
    HAL_Init();
    settings_load();
    adc_init();
    channel_ctrl_init();
    logging_gpio_init();
    pwm_init();
    adr_led_init();
    uart_init();
    CAN_init();
    control_init();     /* param_queue, before the CAN rx tasks can use it */
    adc1_start();
    adc2_start();
    adr_led_set_all(85,85,255);   /* T   nn EST: pure blue, sent by Current_Log_Task */
    adr_led_update();
   // adr_led_set(uint8_t idx, uint8_t r, uint8_t g, uint8_t b)

    xTaskCreate(LV_Charge_Task,
                "lv_charge",
                LV_CHARGE_TASK_STACK,
                NULL,
                LV_CHARGE_TASK_PRIO,
                &lv_charge_task_handle);

    xTaskCreate(CAN_rxTask, "can1_rx",
                CAN_RX_TASK_STACK,
                (void*)CAN1_BUS,
                CAN1_RX_TASK_PRIORITY,
                NULL);
    xTaskCreate(CAN_rxTask, "can2_rx",
                CAN_RX_TASK_STACK,
                (void*)CAN2_BUS,
                CAN2_RX_TASK_PRIORITY,
                NULL);

    xTaskCreate(Shutdown_Log_Task, "shutdown_log_task",
               SHUTDOWN_LOG_TASK_STACK,
               NULL,
               SHUTDOWN_LOG_TASK_PRIO,
               NULL);
    xTaskCreate(Current_Log_Task, "current_log_task",
                CURRENT_LOG_TASK_STACK,
                NULL,
                CURRENT_LOG_TASK_PRIO,
                NULL
                );

    xTaskCreate(PDB_CTRL_Task, "pdb_ctrl_task",
                PDB_CTRL_TASK_STACK,
                NULL,
                PDB_CTRL_TASK_PRIO,
                NULL);
    xTaskCreate(FLASH_Save_Task, "flash_save_task",
                FLASH_SAVE_TASK_STACK,
                NULL,
                FLASH_SAVE_TASK_PRIO ,
                &flash_task_handle);


    xTaskCreate(Fan_Sweep_Task, "fan_sweep_task",
                FAN_SWEEP_TASK_STACK,
                NULL,
                FAN_SWEEP_TASK_PRIO,
                NULL);

    // xTaskCreate(CAN_txTask,"can1_tx");
    // xTaskCreate(CAN_txTask,"can2_tx");
    lamp_check_timer = xTimerCreate("lamp_check",
                                pdMS_TO_TICKS(LAMP_CHECK_DURATION_MS),
                                pdFALSE,
                                NULL,
                                lamp_check_off_cb);

    vTaskStartScheduler();      /* never returns */
    for (;;) {
      /* FUBAR */
    }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    (void)xTask;
    (void)pcTaskName;
    __asm volatile("cpsid i");
    for (;;);
}

/* HAL */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
  if (htim->Instance == TIM6)
  {
    HAL_IncTick();
  }
}
void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

// Turn on the instruction cache (ICACHE->CR |= ICACHE_CR_EN
