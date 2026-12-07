/*

  WS2812B CPU and memory efficient library

  Date: 28.9.2016

  Author: Martin Hubacek
                  http://www.martinhubacek.cz
                  @hubmartin

  Licence: MIT License

*/

#ifndef WS2812B_H_
#define WS2812B_H_

#include "stm32u5xx_hal.h"

// GPIO enable command
#ifndef WS2812B_GPIO_CLK_ENABLE
#define WS2812B_GPIO_CLK_ENABLE() __HAL_RCC_GPIOC_CLK_ENABLE()
#endif
// LED output port
#ifndef WS2812B_PORT
#define WS2812B_PORT GPIOC
#endif
// LED output pins
#ifndef WS2812B_PINS
#define WS2812B_PINS (GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11)
#endif
// Number of LEDs in each strip
#ifndef WS2812B_NUMBER_OF_LEDS
#define WS2812B_NUMBER_OF_LEDS 320
#endif

// Number of paralel output LED strips. Each has its own buffer.
// Supports up to 16 outputs on a single GPIO port
#ifndef WS2812_BUFFER_COUNT
#define WS2812_BUFFER_COUNT 4
#endif

// Reset interval in microseconds. At the current 160 MHz TIM1 clock, the
// 16-bit timer limits this to 409 us; larger values fail during initialization.
#ifndef WS2812B_RESET_US
#define WS2812B_RESET_US 300
#endif

#ifndef WS2812B_DEBUG_PINS
#define WS2812B_DEBUG_PINS 1
#endif

#if (WS2812B_DEBUG_PINS != 0) && (WS2812B_DEBUG_PINS != 1)
#error "WS2812B_DEBUG_PINS must be 0 or 1"
#endif

#ifndef WS2812B_DBG_PORT
#define WS2812B_DBG_PORT GPIOD
#endif
#ifndef WS2812B_DBG_CONV_PIN
#define WS2812B_DBG_CONV_PIN GPIO_PIN_6
#endif
#ifndef WS2812B_DBG_TX_PIN
#define WS2812B_DBG_TX_PIN GPIO_PIN_7
#endif

// DMA error indicator: red user LED LD3 of the NUCLEO-U575ZI-Q (PG2). Latched
// on by the driver at any DMA error and never switched off.
#ifndef WS2812B_DBG_ERR_PORT
#define WS2812B_DBG_ERR_PORT GPIOG
#endif
#ifndef WS2812B_DBG_ERR_PIN
#define WS2812B_DBG_ERR_PIN GPIO_PIN_2
#endif
#ifndef WS2812B_DBG_ERR_CLK_ENABLE
#define WS2812B_DBG_ERR_CLK_ENABLE() __HAL_RCC_GPIOG_CLK_ENABLE()
#endif

#if WS2812B_DEBUG_PINS
#define WS2812B_DBG_CONV(state)                                                \
  (WS2812B_DBG_PORT->BSRR =                                                    \
       ((state) ? (uint32_t)WS2812B_DBG_CONV_PIN                               \
                : ((uint32_t)WS2812B_DBG_CONV_PIN << 16u)))
#define WS2812B_DBG_TX(state)                                                  \
  (WS2812B_DBG_PORT->BSRR = ((state) ? (uint32_t)WS2812B_DBG_TX_PIN            \
                                     : ((uint32_t)WS2812B_DBG_TX_PIN << 16u)))
#define WS2812B_DBG_ERR(state)                                                 \
  (WS2812B_DBG_ERR_PORT->BSRR =                                                \
       ((state) ? (uint32_t)WS2812B_DBG_ERR_PIN                                \
                : ((uint32_t)WS2812B_DBG_ERR_PIN << 16u)))
#else
#define WS2812B_DBG_CONV(state) ((void)0)
#define WS2812B_DBG_TX(state) ((void)0)
#define WS2812B_DBG_ERR(state) ((void)0)
#endif

_Static_assert((WS2812B_NUMBER_OF_LEDS * 24u * 2u) <= 65535u,
               "WS2812B frame exceeds the GPDMA block size limit");
_Static_assert(WS2812_BUFFER_COUNT <= 16u,
               "WS2812B supports at most 16 parallel strips");

// Public functions
// ****************
void ws2812b_init();
void ws2812b_handle();

typedef struct WS2812_BufferItem {
  uint8_t *frameBufferPointer;
  uint32_t frameBufferSize;
  uint8_t channel; // digital output pin/channel
} WS2812_BufferItem;

typedef struct WS2812_Struct {
  WS2812_BufferItem item[WS2812_BUFFER_COUNT];
  // 1 = no frame is in flight (set at the end of the reset pulse, and by
  // ws2812b_init()). Written by the driver, from an interrupt.
  volatile uint8_t transferComplete;
  // Set by the application when the framebuffers hold a new frame. Cleared by
  // ws2812b_handle() as soon as the frame has been converted, which makes the
  // framebuffers free again even if the frame has not been sent yet.
  volatile uint8_t startTransfer;
  volatile uint32_t dmaError; // 0 = OK. Bits set by the driver on a DMA error
} WS2812_Struct;

extern WS2812_Struct ws2812b;

void DMA_TransferCompleteHandler(DMA_HandleTypeDef *DmaHandle);
void DMA_TransferError(DMA_HandleTypeDef *DmaHandle);

#endif /* WS2812B_H_ */
