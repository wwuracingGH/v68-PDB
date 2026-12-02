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
 *      WS2812B driver using SPI3 MOSI (PC12) + DMA.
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
 *      line low long enough for the LEDs to latch possibly greater than 280ns
 *
 *      DMA to prevent stalling and blocking tasks.
 *      
 *      tx_buf: holds every 24 bits of an LED
 *              SPI translation)-> 24 * 8 bits = 24 bytes
 *              (G, R, B, MSB first) each 8 bits long
 *              then adds the reset/EOF bytes >= 50us
 *              Total: 24 * 11 LEDs + 48 rst bytes = 312 bytes
 *      GPDMA_Channel1:
 *          
 **********************************************************************************/
#include "stm32h5xx.h"
#include "main.h"

#include "adr_led.h"

#define WS_0            0xC0U
#define WS_1            0xF8U
#define LEAD_BYTES      1U     /* 0x00 first: MOSI shows byte 0's MSB before SCK starts */
#define LED_BYTES       (ADR_LED_COUNT * 24U)
#define RESET_BYTES     48U    /* 48 x 1.25 us = 60 us low */
#define LED_IRQ_PRIO    10U

static SPI_HandleTypeDef hspi3;
static DMA_HandleTypeDef hdma_spi3_tx;
static uint8_t tx_buf[LEAD_BYTES + LED_BYTES + RESET_BYTES];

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
 *      Clocks, PC12 AF6, SPI3 master TX only, GPDMA1 CH1 -> SPI3 TX.
 *      Sends all-off once. Call before the scheduler starts.
 **********************************************************************************/
void adr_led_init(void) {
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
    __HAL_RCC_GPDMA1_CLK_ENABLE();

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

    /* GPDMA1 CH1 (CH0 is ADC1): tx_buf (bytes, incrementing) -> SPI3 TXDR */
    hdma_spi3_tx.Instance                   = GPDMA1_Channel1;
    hdma_spi3_tx.Init.Request               = GPDMA1_REQUEST_SPI3_TX;
    hdma_spi3_tx.Init.BlkHWRequest          = DMA_BREQ_SINGLE_BURST;
    hdma_spi3_tx.Init.Direction             = DMA_MEMORY_TO_PERIPH;
    hdma_spi3_tx.Init.SrcInc                = DMA_SINC_INCREMENTED;
    hdma_spi3_tx.Init.DestInc               = DMA_DINC_FIXED;
    hdma_spi3_tx.Init.SrcDataWidth          = DMA_SRC_DATAWIDTH_BYTE;
    hdma_spi3_tx.Init.DestDataWidth         = DMA_DEST_DATAWIDTH_BYTE;  /* byte */
    hdma_spi3_tx.Init.Priority              = DMA_LOW_PRIORITY_LOW_WEIGHT;
    hdma_spi3_tx.Init.SrcBurstLength        = 1;
    hdma_spi3_tx.Init.DestBurstLength       = 1;
    hdma_spi3_tx.Init.TransferAllocatedPort = DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT0;
    hdma_spi3_tx.Init.TransferEventMode     = DMA_TCEM_BLOCK_TRANSFER;
    hdma_spi3_tx.Init.Mode                  = DMA_NORMAL;
    HAL_DMA_Init(&hdma_spi3_tx);
    __HAL_LINKDMA(&hspi3, hdmatx, hdma_spi3_tx);

    /* SPI3: 51.2 MHz / 8 = 6.4 MHz, 8-bit, TX only, no gap between bytes.
     * KeepIOState off: SPI releases MOSI when disabled, the pull-down holds it until
     * the TX callback hands PC12 back to led_pin_idle() */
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

    HAL_NVIC_SetPriority(GPDMA1_Channel1_IRQn, LED_IRQ_PRIO, 0);
    HAL_NVIC_EnableIRQ(GPDMA1_Channel1_IRQn);
    HAL_NVIC_SetPriority(SPI3_IRQn, LED_IRQ_PRIO, 0);
    HAL_NVIC_EnableIRQ(SPI3_IRQn);

    //adr_led_set(0, 255, 0, 0);
   // adr_led_set(1, 0, 255, 0);
    adr_led_update();
}

/**********************************************************************************
 * adr_led_set
 *
 * Function:
 *      Write one LED's colour straight into the SPI buffer (GRB, MSB first).
 *      Nothing goes out until adr_led_show().
 **********************************************************************************/
void adr_led_set(uint8_t idx, uint8_t r, uint8_t g, uint8_t b) {
    if (idx >= ADR_LED_COUNT) {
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
 *      Start sending the buffer (~390 us). Skipped if the previous
 *      frame is active.
 **********************************************************************************/
void adr_led_update(void) {
    /* command already running */
    if (HAL_SPI_GetState(&hspi3) != HAL_SPI_STATE_READY) {
        return;
    }
    led_pin_spi();
    if (HAL_SPI_Transmit_DMA(&hspi3, tx_buf, sizeof(tx_buf)) != HAL_OK) {
        led_pin_idle();
    }
}

void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi) {
    if (hspi->Instance == SPI3) {
        led_pin_idle();
    }
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi) {
    if (hspi->Instance == SPI3) {
        led_pin_idle();
    }
}

/* Handlers */
void GPDMA1_Channel1_IRQHandler(void) {
    HAL_DMA_IRQHandler(&hdma_spi3_tx);
}

void SPI3_IRQHandler(void) {
    HAL_SPI_IRQHandler(&hspi3);
}
