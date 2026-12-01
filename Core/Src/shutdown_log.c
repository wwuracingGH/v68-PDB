/**********************************************************************************
 * shutdown_log.c
 *
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 11/7/26
 *
 * Version: 0.1 v68
 *
 * Function:
 *      Shutdown taps will trigger an interrupt, CAN will log when they shutdown
 *      and when the shutdown flag is cleared
 **********************************************************************************/
#include "shutdown_log.h"
#include "main.h"
#include "sys_params.h"
#include "can.h"                /* CAN_sendmessage */
#include "canDefinitions.h"     /* PDB_ShutdownTap_Log, PDB_CANID_SHUTDOWN_TAP_LOG */
#include "control.h"            /* PDB_state */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#define SHUTDOWN_IRQ_PRIO   6U     /* Shutdown log priority */
#define SHUTDOWN_QUEUE_LEN  32U

static QueueHandle_t     shutdown_queue;
static volatile uint32_t shutdown_drops;

void exti_edge(uint16_t pin, uint8_t active);   /* defined below, used by the HAL EXTI callbacks */

/* GPIO params struct */
typedef struct {
    GPIO_TypeDef *port;
    uint16_t      pin;          /* GPIO_PIN_x mask */
} shutdown_pin_t;

/* Array of GPIO pins to its respective shutdown type */
static const shutdown_pin_t shutdown_pins[SHUTDOWN_NUM] = {
    [CP_ESTOP]   = { CP_ESTOP_VT_GPIO_Port, CP_ESTOP_VT_Pin },  /* PC6,  EXTI6  */
    [BSPD]       = { BSPD_VT_GPIO_Port,     BSPD_VT_Pin     },  /* PC7,  EXTI7  */
    [BOTS]       = { BOTS_VT_GPIO_Port,     BOTS_VT_Pin     },  /* PD2,  EXTI2  */
    [R_ESTOP]    = { R_ESTOP_VT_GPIO_Port,  R_ESTOP_VT_Pin  },  /* PB8,  EXTI8  */
    [LVBB]       = { LVBB_VT_GPIO_Port,     LVBB_VT_Pin     },  /* PC11, EXTI11 */
    [L_ESTOP]    = { L_ESTOP_VT_GPIO_Port,  L_ESTOP_VT_Pin  },  /* PB14, EXTI14 */
    [I_SWITCH]   = { I_SWITCH_VT_GPIO_Port, I_SWITCH_VT_Pin },  /* PB15, EXTI15 */
};
/* Interrupt handlers */
void EXTI2_IRQHandler(void)  { HAL_GPIO_EXTI_IRQHandler(BOTS_VT_Pin);     }
void EXTI6_IRQHandler(void)  { HAL_GPIO_EXTI_IRQHandler(CP_ESTOP_VT_Pin); }
void EXTI7_IRQHandler(void)  { HAL_GPIO_EXTI_IRQHandler(BSPD_VT_Pin);     }
void EXTI8_IRQHandler(void)  { HAL_GPIO_EXTI_IRQHandler(R_ESTOP_VT_Pin);  }
void EXTI11_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(LVBB_VT_Pin);     }
void EXTI14_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(L_ESTOP_VT_Pin);  }
void EXTI15_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(I_SWITCH_VT_Pin); }

/* Converts a GPIO pin to its respective EXTI #*/
static IRQn_Type exti_irq(uint16_t pin) {
    return (IRQn_Type)(EXTI0_IRQn + __builtin_ctz(pin));
}

/**********************************************************************************
 * logging_gpio_init
 *
 * Function:
 *      Sets every shutdown signal as an input with an interrupt on both edges.
 *      Rising = shutdown, falling = cleared. Shutdown_Log_Task seeds the state from
 *      the pin levels, so a tap that's already high at boot is counted.
 **********************************************************************************/
void logging_gpio_init(void) {
    /* Make the Queue for holding shutdown logs */
    shutdown_queue = xQueueCreate(SHUTDOWN_QUEUE_LEN, sizeof(shutdown_event_t));
    if (shutdown_queue == NULL) {
        Error_Handler();
    }

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();   /* BOTS on PD2 */

    /* EXTI line (2, 6, 7, 8, 11, 14, 15) */
    GPIO_InitTypeDef gpio = {
        .Mode = GPIO_MODE_IT_RISING_FALLING,
        .Pull = GPIO_NOPULL,
    };

    /* Set NVIC EXTI params for each shutdown tap */
    for (uint32_t s = 0; s < SHUTDOWN_NUM; s++) {
        gpio.Pin = shutdown_pins[s].pin;
        HAL_GPIO_Init(shutdown_pins[s].port, &gpio);
        __HAL_GPIO_EXTI_CLEAR_IT(shutdown_pins[s].pin); /* drop edges from before init */
        HAL_NVIC_SetPriority(exti_irq(shutdown_pins[s].pin), SHUTDOWN_IRQ_PRIO, 0);
        HAL_NVIC_EnableIRQ(exti_irq(shutdown_pins[s].pin));
    }
}

void HAL_GPIO_EXTI_Rising_Callback(uint16_t GPIO_Pin)  { exti_edge(GPIO_Pin, 1U); }  /* shutdown */
void HAL_GPIO_EXTI_Falling_Callback(uint16_t GPIO_Pin) { exti_edge(GPIO_Pin, 0U); }  /* cleared  */

/**********************************************************************************
 * exti_edge
 *
 * Function:
 *      Find out which tap triggered and its characteristics.
 **********************************************************************************/
void exti_edge(uint16_t pin, uint8_t active) {
    for (uint32_t i = 0; i < SHUTDOWN_NUM; i++) {
        /* Look for the matching pin */
        if (shutdown_pins[i].pin == pin) {
            shutdown_changed((shutdown_t)i, active);
            /* TODO: add state change here */
            return;
        }
    }
}

/**********************************************************************************
 * shutdown_read
 *
 * Function:
 *      Current level of a signal: 1 = high, 0 = low (or out of range).
 *      Basic function.
 **********************************************************************************/
uint8_t shutdown_read(shutdown_t sig) {
    if ((uint32_t)sig >= SHUTDOWN_NUM) {
        return 0;
    }

    /* Get the signals input state (shutdown) */
    return (shutdown_pins[sig].port->IDR & shutdown_pins[sig].pin) ? 1U : 0U;
}

/**********************************************************************************
 * shutdown_changed
 *
 * Function:
 *      Runs in the EXTI ISR on every edge. Queues what shutdown, when in ticks,
 *      and whether it was new or cleared state. A full
 *      queue drops it and counts it (shutdown_dropped()). SHUTDOWN_IRQ_PRIO must stay
 *      at or below configMAX_SYSCALL_INTERRUPT_PRIORITY (numerically >= 5) for the
 *      FromISR calls.
 **********************************************************************************/
void shutdown_changed(shutdown_t sig, uint8_t active) {
    BaseType_t       woken = pdFALSE;
    shutdown_event_t e = {
        .tick   = xTaskGetTickCountFromISR(), /* Important to use the ISR version */
        .sig    = (uint8_t)sig,
        .active = active,
    };

    /* If the Queue overflows log the number of drops */
    if (xQueueSendFromISR(shutdown_queue, &e, &woken) != pdTRUE) {
        shutdown_drops++;
    }
    portYIELD_FROM_ISR(woken);
}

/**********************************************************************************
 * shutdown_get_event
 *
 * Function:
 *      Task side. Pulls the oldest queued edge, waiting up to `wait` ticks.
 *
 * Returns:
 *      true = *e filled, false = timed out
 **********************************************************************************/
bool shutdown_get_event(shutdown_event_t *e, TickType_t wait) {
    return xQueueReceive(shutdown_queue, e, wait) == pdTRUE;
}

/**********************************************************************************
 * shutdown_dropped
 *
 * Function:
 *      Return the amount of dropped shutdown logs.
 **********************************************************************************/
uint32_t shutdown_dropped(void) {
    return shutdown_drops;
}

/********************************** FreeRTOS Tasks ********************************/

/**********************************************************************************
 * shutdown_dropped
 *
 * Function:
 *      Processes shutdown tap changes. Updates the PDB State shutdown bit map as well
 **********************************************************************************/
void Shutdown_Log_Task(void* params) {
    (void)params;
    shutdown_event_t e;

    /* Edges only report changes, so start from the levels already on the pins. Edges
     * queued since logging_gpio_init() replay on top and the last one wins */
    for (uint32_t s = 0; s < SHUTDOWN_NUM; s++) {
        if (shutdown_read((shutdown_t)s)) {
            PDB_state.shutdown_state |= (uint16_t)(1U << s);
        }
    }

    for (;;) {
        if (xQueueReceive(shutdown_queue, &e, portMAX_DELAY) == pdTRUE) {
            /* Running bitmap of open taps, this task is its only writer */
            uint16_t bit = (uint16_t)(1U << e.sig);
            if (e.active) {
                PDB_state.shutdown_state |= bit;
            } else {
                PDB_state.shutdown_state &= (uint16_t)~bit;
            }

            PDB_ShutdownTap_Log log = {
                .tick   = e.tick,
                .sig    = e.sig,
                .active = e.active,
                .state  = PDB_state.shutdown_state,
            };
            CAN_sendmessage(FDCAN1, PDB_CANID_SHUTDOWN_TAP_LOG, sizeof log, (uint8_t *)&log);
        }
    }
}
