/**********************************************************************************
 * adr_LED.h
 *
 * Author:  WWU FSAE
 *          Jackson Newman
 *
 * Last Updated: 11/28/26
 *
 * Version: 0.1 v68
 *
 * Function:
 *      WS2812B addressable LED.
 **********************************************************************************/
#ifndef ADR_LED_H
#define ADR_LED_H

#include <stdint.h>
#include "canDefinitions.h"

#define ADR_LED_COUNT       11U
/* Brightness scale 0-255 applied in adr_led_set(). Full white is ~60 mA per LED */
#define ADR_LED_BRIGHTNESS  200U

// lil state machine im making to change what the LEDs are displaying
typedef enum {
    BUS_VOLTAGE_MODE     = 0,
    BUS_CURRENT_MODE  	 = 1,
    RAINBOW_MODE 		 = 2,
} LED_State_t;

#define ADR_LED_DEFAULT_MODE BUS_VOLTAGE_MODE
#define ADR_LED_UPDATE_MS    50U

/* Current display: ten segments, one additional bright LED per 1.5 A. */
#define BUS_CURRENT_LED_COUNT 10U
#define BUS_CURRENT_MAX_MA    15000

#define RAINBOW_LED_COUNT     10U
#define RAINBOW_PULSE_FRAMES  ((RAINBOW_LED_COUNT + 4U) * 4U)
#define RAINBOW_CYCLE_FRAMES  (RAINBOW_PULSE_FRAMES * 4U)
#define RAINBOW_HUE_SPACING   32U  /* About 7.5 degrees between adjacent LEDs. */

// estimating our batteries open circuit voltage at different states of charge
#define BATTERY_SOC_COUNT 10U
#define BATTERY_AVG_SAMPLES 20U
#define BATTERY_HYSTERESIS_MV 20  /* Total gap between rising and falling thresholds */
#define BATTERY_SOC_ESTIMATE {12800, 13050, 13250, 13400, 13530, 13670, 13700, 13850, 14000, 14300}

// Source resistance seen by the PDB, in milliohms (battery + wiring + contacts).
#define BATTERY_IR_ESTIMATE 140


void adr_led_init(void);
void adr_led_set(uint8_t idx, uint8_t r, uint8_t g, uint8_t b);
void adr_led_set_all(uint8_t r, uint8_t g, uint8_t b);
void adr_led_clear(void);
void adr_led_update(void);
void ADR_LED_Task(void *params);
void adr_led_voltage_mode(void);
void adr_led_current_mode(void);
void adr_led_rainbow_mode(void);
void adr_led_charge_mode(uint8_t SOC_estimate_count);
/* Task-side copy of the latest measurements; does not touch the DMA buffer. */
void adr_led_publish_status(const PDB_Status *status);

#endif
