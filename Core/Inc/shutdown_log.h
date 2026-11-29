/**********************************************************************************
 * shutdown_log.h
 *
 * Author:  WWU FSAE 
 *          Jackson Newman
 * 
 * Last Uptdated: 11/9/26
 *
 * Version: 0.1 v68
 **********************************************************************************/
#ifndef SHUTDOWN_LOG_H
#define SHUTDOWN_LOG_H
#include <stdint.h>
#include <stdbool.h>
#include "FreeRTOS.h"

typedef enum{
    CP_ESTOP,
    BSPD,
    BOTS,
    R_ESTOP,
    LVBB,
    L_ESTOP,
    I_SWITCH,       /* Inertia switch */
    SHUTDOWN_NUM,
    NULL_SHUTDOWN
} shutdown_t;

/* One shutdown tap change, queued by the EXTI ISR for the logging task */
typedef struct {
    TickType_t tick;            /* tick count when it changed (1 ms) */
    uint8_t    sig;             /* shutdown_t*/
    uint8_t    active;          /* 1 = new shutdown, 0 = cleared */
} shutdown_event_t;

void     logging_gpio_init(void);
uint8_t  shutdown_read(shutdown_t sig);

/* EXTI ISR, every edge: queues a shutdown_event_t, nothing else */
void     shutdown_changed(shutdown_t sig, uint8_t active);

/* Task side: next queued edge, waits up to `wait` ticks. false = nothing came */
bool     shutdown_get_event(shutdown_event_t *e, TickType_t wait);
uint32_t shutdown_dropped(void);    /* edges lost to a full queue */

#endif
