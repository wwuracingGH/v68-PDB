/**********************************************************************************
 * adr_LED.c
 *
 * Author:  WWU FSAE
 *          Jackson Newman
 *
 * Last Updated: 11/28/26
 *
 * Version: 0.1 v68
 *
 * Function:
 *      WS2812B driver using SPI3 MOSI (PC12).
 *      
 *      Method from:
 *      newinnovations.nl/post/controlling-ws2812-and-ws2812b-using-only-stm32-spi
 *
 *      SPI3 = 51.2 MHz (PLL2P) / 8 = 6.4 MHz = 156.25 ns per SPI bit
 *          So we make each command 8 bits or 1.25us total for one "bit" transmitted
 *          So SPI Byte = one WS2812B bit.
 *
 *          per the data sheet (T0H 0.40 / T0L 0.85, T1H 0.80 / T1L 0.45, +-0.15 us):
 *          '0' = 0xC0 (11000000) -> 0.31 us high / 0.94 us low
 *          '1' = 0xF8 (11111000) -> 0.78 us high / 0.47 us low
 *      24 bytes per LED (G, R, B, MSB first), then RESET_BYTES of 0x00 to hold the
 *      line low for reset. The task leaves additional idle time between frames.
 *
 *      One frame takes 313 bytes / 6.4 Mbit/s = 391 us. The LED task
 *      services the FIFO with interrupts enabled and a cycle-count deadline.
 **********************************************************************************/
#include "stm32h5xx.h"
#include "main.h"

#include "adr_led.h"
#include "config.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#define WS_0            0xC0U
#define WS_1            0xF8U
#define LEAD_BYTES      1U     /* 0x00 first: MOSI shows byte 0's MSB before SCK starts */
#define LED_BYTES       (ADR_LED_COUNT * 24U)
#define RESET_BYTES     48U    /* 48 x 1.25 us = 60 us low */
#define LED_TIMEOUT_CYCLES (SYS_CLK_HZ / 500U)  /* 2 ms */

static SPI_HandleTypeDef hspi3;
static uint8_t tx_buf[LEAD_BYTES + LED_BYTES + RESET_BYTES];
typedef struct {
    int32_t lv_current;
    uint8_t charging;
    uint8_t soc_count;
} led_status_t;

static QueueHandle_t led_status_queue;
static const uint16_t battery_soc_estimate[] = BATTERY_SOC_ESTIMATE;
static int16_t charge_pulse_position;   /* Quarter-LED steps, reset when charging stops. */
static uint16_t rainbow_frame;
/* Watch in STM32CubeIDE Live Expressions. */
static volatile uint32_t led_frames_sent;
static volatile uint32_t led_tx_errors;


/* PC12 is a GPIO driven low while idle, AF6 (SPI3_MOSI) only while a frame is sent */
static void led_pin_idle(void) {
    GPIOC->BSRR  = GPIO_BSRR_BR12;
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODE12) | GPIO_MODER_MODE12_0;
}

static void led_pin_spi(void) {
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODE12) | GPIO_MODER_MODE12_1;
}

/**********************************************************************************
 * adr_led_init
 *
 * Function:
 *      Clocks, PC12 AF6, SPI3 master TX only.
 *      Initializes hardware and the status queue without transmitting.
 *      Call before the scheduler starts; ADR_LED_Task owns the SPI buffer.
 **********************************************************************************/
void adr_led_init(void) {
    led_status_queue = xQueueCreate(1U, sizeof(led_status_t));
    if (led_status_queue == NULL) {
        Error_Handler();
    }

    /* HSI 64 MHz / M 16 = 4 MHz in (range 4-8 MHz) -> x N 64 = 256 MHz VCO (wide) -> / P 5 */
    RCC_PeriphCLKInitTypeDef clk = {
        .PeriphClockSelection = RCC_PERIPHCLK_SPI3,
        .Spi3ClockSelection   = RCC_SPI3CLKSOURCE_PLL2P,
        .PLL2 = {
            .PLL2Source   = RCC_PLL2_SOURCE_HSI,
            .PLL2M        = 16,
            .PLL2N        = 64,
            .PLL2P        = 5,
            .PLL2Q        = 2,
            .PLL2R        = 2,
            .PLL2RGE      = RCC_PLL2_VCIRANGE_2,
            .PLL2VCOSEL   = RCC_PLL2_VCORANGE_WIDE,
            .PLL2FRACN    = 0,
            .PLL2ClockOut = RCC_PLL2_DIVP,
        },
    };
    HAL_RCCEx_PeriphCLKConfig(&clk);
    __HAL_RCC_SPI3_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* PC12: AF6 + pull-down set here, then held as a GPIO driven low until a frame */
    GPIO_InitTypeDef gpio = {
        .Pin       = GPIO_PIN_12,
        .Mode      = GPIO_MODE_AF_PP,
        .Pull      = GPIO_PULLDOWN,
        .Speed     = GPIO_SPEED_FREQ_HIGH,
        .Alternate = GPIO_AF6_SPI3,
    };
    HAL_GPIO_Init(GPIOC, &gpio);
    led_pin_idle();

    /* SPI3: 51.2 MHz / 8 = 6.4 MHz, 8-bit, TX only, no gap between bytes.
     * KeepIOState off: SPI releases MOSI when disabled, the pull-down holds it until
     * the task hands PC12 back to led_pin_idle() */
    hspi3.Instance                      = SPI3;
    hspi3.Init.Mode                     = SPI_MODE_MASTER;
    hspi3.Init.Direction                = SPI_DIRECTION_2LINES_TXONLY;
    hspi3.Init.DataSize                 = SPI_DATASIZE_8BIT;
    hspi3.Init.CLKPolarity              = SPI_POLARITY_LOW;
    hspi3.Init.CLKPhase                 = SPI_PHASE_1EDGE;
    hspi3.Init.NSS                      = SPI_NSS_SOFT;
    hspi3.Init.BaudRatePrescaler        = SPI_BAUDRATEPRESCALER_8;
    hspi3.Init.FirstBit                 = SPI_FIRSTBIT_MSB;
    hspi3.Init.TIMode                   = SPI_TIMODE_DISABLE;
    hspi3.Init.CRCCalculation           = SPI_CRCCALCULATION_DISABLE;
    hspi3.Init.CRCPolynomial            = 0x7;
    hspi3.Init.NSSPMode                 = SPI_NSS_PULSE_ENABLE;
    hspi3.Init.NSSPolarity              = SPI_NSS_POLARITY_LOW;
    hspi3.Init.FifoThreshold            = SPI_FIFO_THRESHOLD_01DATA;
    hspi3.Init.MasterSSIdleness         = SPI_MASTER_SS_IDLENESS_00CYCLE;
    hspi3.Init.MasterInterDataIdleness  = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
    hspi3.Init.MasterReceiverAutoSusp   = SPI_MASTER_RX_AUTOSUSP_DISABLE;
    hspi3.Init.MasterKeepIOState        = SPI_MASTER_KEEP_IO_STATE_DISABLE;
    hspi3.Init.IOSwap                   = SPI_IO_SWAP_DISABLE;
    hspi3.Init.ReadyMasterManagement    = SPI_RDY_MASTER_MANAGEMENT_INTERNALLY;
    hspi3.Init.ReadyPolarity            = SPI_RDY_POLARITY_HIGH;
    if (HAL_SPI_Init(&hspi3) != HAL_OK) {
        Error_Handler();
    }
}

/**********************************************************************************
 * adr_led_set
 *
 * Function:
 *      Write one LED's colour straight into the SPI buffer (GRB, MSB first).
 *      Nothing goes out until adr_led_update(). Call from the LED task while idle.
 **********************************************************************************/
void adr_led_set(uint8_t idx, uint8_t r, uint8_t g, uint8_t b) {
    if (idx >= ADR_LED_COUNT || HAL_SPI_GetState(&hspi3) != HAL_SPI_STATE_READY) {
        return;
    }
    const uint8_t grb[3] = {
        (uint8_t)((g * (ADR_LED_BRIGHTNESS + 1U)) >> 8),
        (uint8_t)((r * (ADR_LED_BRIGHTNESS + 1U)) >> 8),
        (uint8_t)((b * (ADR_LED_BRIGHTNESS + 1U)) >> 8),
    };
    uint8_t *p = &tx_buf[LEAD_BYTES + idx * 24U];
    for (uint8_t c = 0; c < 3U; c++) {
        for (uint8_t mask = 0x80U; mask != 0U; mask >>= 1) {
            *p++ = (grb[c] & mask) ? WS_1 : WS_0;
        }
    }
}

void adr_led_set_all(uint8_t r, uint8_t g, uint8_t b) {
    for (uint8_t i = 0; i < ADR_LED_COUNT; i++) {
        adr_led_set(i, r, g, b);

    }
}

void adr_led_clear(void) {
    adr_led_set_all(0, 0, 0);
}

/**********************************************************************************
 * adr_led_update
 *
 * Function:
 *      Send one frame. Only ADR_LED_Task owns SPI3. The DWT counter is
 *      enabled by delay_init() before the scheduler starts.
 **********************************************************************************/
void adr_led_update(void) {
    if (HAL_SPI_GetState(&hspi3) != HAL_SPI_STATE_READY) {
        return;
    }

    const uint32_t start = DWT->CYCCNT;
    led_pin_spi();
    MODIFY_REG(SPI3->CR2, SPI_CR2_TSIZE, sizeof(tx_buf));
    SET_BIT(SPI3->CR1, SPI_CR1_SPE);
    SET_BIT(SPI3->CR1, SPI_CR1_CSTART);

    for (uint32_t n = 0; n < sizeof(tx_buf); n++) {
        while (!(SPI3->SR & SPI_SR_TXP)) {
            if (DWT->CYCCNT - start >= LED_TIMEOUT_CYCLES) {
                goto timeout;
            }
        }
        /* One byte per WS2812 bit. A word write would enqueue four bytes. */
        *(__IO uint8_t *)&SPI3->TXDR = tx_buf[n];
    }
    while (!(SPI3->SR & SPI_SR_EOT)) {
        if (DWT->CYCCNT - start >= LED_TIMEOUT_CYCLES) {
            goto timeout;
        }
    }
    led_pin_idle();
    SPI3->IFCR = SPI_IFCR_EOTC | SPI_IFCR_TXTFC;
    CLEAR_BIT(SPI3->CR1, SPI_CR1_SPE);
    led_frames_sent++;
    return;

timeout:
    /* A timeout can leave CSTART set and the FIFO full. Hold DIN low
     * through reset and retry on the next LED task iteration. */
    led_pin_idle();
    led_tx_errors++;
    __HAL_RCC_SPI3_FORCE_RESET();
    __HAL_RCC_SPI3_RELEASE_RESET();
    if (HAL_SPI_Init(&hspi3) != HAL_OK) {
        led_tx_errors++;
    }
}

/* Only Current_Log_Task feeds this filter, once per fresh 10 ms sample.
 * Pair voltage and current before averaging so load steps stay aligned. */
static uint8_t battery_soc_update(int32_t voltage_mv, int32_t current_ma) {
    static int32_t samples[BATTERY_AVG_SAMPLES];
    static int32_t sum;
    static uint8_t next, count, level;
    const int32_t margin = count ? BATTERY_HYSTERESIS_MV / 2 : 0;

    sum -= samples[next];
    samples[next] = voltage_mv + current_ma * BATTERY_IR_ESTIMATE / 1000;
    sum += samples[next];
    next = (next + 1U) % BATTERY_AVG_SAMPLES;
    if (count < BATTERY_AVG_SAMPLES) {
        count++;
    }

    /* Start at the nominal thresholds, then require a full band to reverse. */
    /* Compare sums to avoid rounding the mean at a threshold. */
    if (level > 0U && sum < count * battery_soc_estimate[level - 1U]) {
        while (level > 0U && sum <= count * (battery_soc_estimate[level - 1U] - margin)) {
            level--;
        }
    } else {
        while (level < BATTERY_SOC_COUNT && sum >= count * (battery_soc_estimate[level] + margin)) {
            level++;
        }
    }
    return level;
}

void adr_led_publish_status(const PDB_Status *status) {
    if (led_status_queue != NULL && status != NULL) {
        const led_status_t display = {
            .lv_current = status->lv_current,
            .charging = status->charging,
            .soc_count = battery_soc_update(status->lv_voltage, status->lv_current),
        };
        xQueueOverwrite(led_status_queue, &display);
    }
}

void ADR_LED_Task(void *params) {
    (void)params;
    LED_State_t state = ADR_LED_DEFAULT_MODE;

    /* Allow a full reset interval with DIN low before the first encoded frame. */
    vTaskDelay(pdMS_TO_TICKS(1U));
    adr_led_clear();

    for (;;) {
        if (HAL_SPI_GetState(&hspi3) == HAL_SPI_STATE_READY) {
            switch (state) {
            case BUS_VOLTAGE_MODE:
                adr_led_voltage_mode();
                break;
            case BUS_CURRENT_MODE:
                adr_led_current_mode();
                break;
            case RAINBOW_MODE:
                adr_led_rainbow_mode();
                break;
            default:
                adr_led_clear();
                break;
            }
            adr_led_update();
        }

        vTaskDelay(pdMS_TO_TICKS(ADR_LED_UPDATE_MS));
    }
}


/**********************************************************************************
 * Battery segments fill from red (LED 9) toward green (LED 0).
 **********************************************************************************/
void adr_led_voltage_mode(void) {
    led_status_t status;
    if (xQueuePeek(led_status_queue, &status, 0) != pdTRUE) {
        return;
    }

    uint8_t SOC_estimate_count = status.soc_count;

    // Outside charging, battery SOC determines how many segments are bright.
    if (status.charging != 1U) {
        charge_pulse_position = 0;

        for (uint8_t i = BATTERY_SOC_COUNT - SOC_estimate_count; i < BATTERY_SOC_COUNT; i++) {
            uint8_t red = 250U * i / (BATTERY_SOC_COUNT - 1U);
            adr_led_set(i, red, 250 - red, 0);
        }

        for (uint8_t i = 0U; i < BATTERY_SOC_COUNT - SOC_estimate_count; i++) {
            adr_led_set(i, 250 * 0.03, 200 * 0.03, 150 * 0.03);
        }

        // leave the state LED off for right now
        for (uint8_t i = BATTERY_SOC_COUNT; i < ADR_LED_COUNT; i++) {
            adr_led_set(i, 0, 0, 0);
        }
    } else {
        adr_led_charge_mode(SOC_estimate_count);
    }
}


/**********************************************************************************
 * adr_led_current_mode
 *
 * Function:
 *      This one should send a green to red gradient depending on how much current
 *      the LV system is currently drawing
 **********************************************************************************/
void adr_led_current_mode(void) {
    led_status_t status;
    if (xQueuePeek(led_status_queue, &status, 0) != pdTRUE) {
        return;
    }

    // positive currents only
    int32_t current_mA = status.lv_current;
    if (current_mA < 0) {
        current_mA = 0;
    } else if (current_mA > BUS_CURRENT_MAX_MA) {
        current_mA = BUS_CURRENT_MAX_MA;
    }

    uint8_t current_count = current_mA * BUS_CURRENT_LED_COUNT / BUS_CURRENT_MAX_MA;

    for (uint8_t i = 0U; i < current_count; i++) {
        uint8_t red = 250U * i / (BUS_CURRENT_LED_COUNT - 1U);
        adr_led_set(i, red, 250 - red, 0);
    }

    for (uint8_t i = current_count; i < BUS_CURRENT_LED_COUNT; i++) {
        uint8_t red = 250U * i / (BUS_CURRENT_LED_COUNT - 1U);
        adr_led_set(i, red * 3 / 10, (250 - red) * 3 / 10, 0);
    }

    for (uint8_t i = BUS_CURRENT_LED_COUNT; i < ADR_LED_COUNT; i++) {
        adr_led_set(i, 0, 0, 0);
    }
}


/**********************************************************************************
 * adr_led_rainbow_mode
 *
 * Function:
	This one should just send a pulsed rainbow gradient. Ngl, I just botted the fuck
	out of this one cause its not very important
 **********************************************************************************/
void adr_led_rainbow_mode(void) {
    if (HAL_SPI_GetState(&hspi3) != HAL_SPI_STATE_READY) {
        return;
    }

    /* Quarter-LED movement, including a fade beyond each end of the strip. */
    uint16_t pulse_frame = rainbow_frame % RAINBOW_PULSE_FRAMES;
    int16_t pulse_position = pulse_frame;
    if (pulse_frame >= (RAINBOW_LED_COUNT + 2U) * 4U) {
        pulse_position -= (int16_t)RAINBOW_PULSE_FRAMES;
    }
    uint16_t hue_offset = rainbow_frame * 1530U / RAINBOW_CYCLE_FRAMES;

    for (uint8_t i = 0U; i < RAINBOW_LED_COUNT; i++) {
        /* Closely spaced hues share similar colours; the wheel changes slowly. */
        uint16_t hue = (i * RAINBOW_HUE_SPACING + 1530U - hue_offset) % 1530U;
        uint8_t blend = hue % 255U;
        uint8_t r = 0U, g = 0U, b = 0U;
        switch (hue / 255U) {
        case 0: r = 255U;         g = blend;        break; /* red -> yellow */
        case 1: r = 255U - blend; g = 255U;         break; /* yellow -> green */
        case 2: g = 255U;         b = blend;        break; /* green -> cyan */
        case 3: g = 255U - blend; b = 255U;         break; /* cyan -> blue */
        case 4: r = blend;        b = 255U;         break; /* blue -> magenta */
        case 5: r = 255U;         b = 255U - blend; break; /* magenta -> red */
        }

        int16_t distance = (int16_t)(i * 4U) - pulse_position;
        if (distance < 0) {
            distance = -distance;
        }
        uint8_t brightness_percent = 10U;
        if (distance < 8) {
            brightness_percent += 90U * (8 - distance) / 8U;
        }

        adr_led_set(i, r * brightness_percent / 100U,
                       g * brightness_percent / 100U,
                       b * brightness_percent / 100U);
    }

    for (uint8_t i = RAINBOW_LED_COUNT; i < ADR_LED_COUNT; i++) {
        adr_led_set(i, 0, 0, 0);
    }
    rainbow_frame = (rainbow_frame + 1U) % RAINBOW_CYCLE_FRAMES;
}


/**********************************************************************************
 * adr_led_charge_mode
 *
 * Function:
		This one should be exactly like the voltage SOC mode one but now it sends
		a pulse through to show that its charging
 **********************************************************************************/
void adr_led_charge_mode(uint8_t SOC_estimate_count) {

    for (uint8_t i = 0U; i < BATTERY_SOC_COUNT; i++) {
        int16_t distance = (int16_t)(i * 4) - charge_pulse_position;
        if (distance < 0) {
            distance = -distance;
        }

        uint8_t brightness_percent = i < SOC_estimate_count ? 30U : 2U;
        const uint8_t peak_percent = i < SOC_estimate_count ? 100U : 23U;
        if (distance < 8) {
            uint8_t pulse_strength = peak_percent - brightness_percent;
            brightness_percent += pulse_strength * (8 - distance) / 8;
        }

        uint8_t index = BATTERY_SOC_COUNT - 1U - i;
        if (i >= SOC_estimate_count) {
            adr_led_set(index, 250U * brightness_percent / 100U,
                               200U * brightness_percent / 100U,
                               150U * brightness_percent / 100U);
            continue;
        }
        uint8_t red = 250U * index / (BATTERY_SOC_COUNT - 1U);
        adr_led_set(index, red * brightness_percent / 100,
                           (250 - red) * brightness_percent / 100, 0);
    }

    for (uint8_t i = BATTERY_SOC_COUNT; i < ADR_LED_COUNT; i++) {
        adr_led_set(i, 0, 0, 0);
    }

    charge_pulse_position++;
    if (charge_pulse_position >= (int16_t)((BATTERY_SOC_COUNT + 2U) * 4U)) {
        charge_pulse_position = -8;
    }
}
