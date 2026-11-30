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

#define ADR_LED_COUNT       11U
/* Brightness scale 0-255 applied in adr_led_set(). Full white is ~60 mA per LED */
#define ADR_LED_BRIGHTNESS  64U

void adr_led_init(void);
void adr_led_set(uint8_t idx, uint8_t r, uint8_t g, uint8_t b);
void adr_led_set_all(uint8_t r, uint8_t g, uint8_t b);
void adr_led_clear(void);
void adr_led_update(void);
uint8_t adr_led_busy(void);

#endif
