/*

  WS2812B CPU and memory efficient library

  Date: 28.9.2016

  Author: Martin Hubacek
                  http://www.martinhubacek.cz
                  @hubmartin

  Licence: MIT License

*/

#include <stdbool.h>

#include "main.h"
#include "stm32u5xx_hal.h"
#include "ws2812b.h"

WS2812_Struct ws2812b;

// Two full-frame bit buffers (double buffering), one halfword per serialized
// data bit. One is read by the DMA while the other one is filled by the CPU.
// See ws2812b_handle() for how they are swapped.
static uint16_t ws2812bDmaBitBuffer[2][WS2812B_NUMBER_OF_LEDS * 24u];

// Gamma correction table
const uint8_t gammaTable[] = {
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   1,
    1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   2,   2,   2,   2,
    2,   2,   2,   2,   3,   3,   3,   3,   3,   3,   3,   4,   4,   4,   4,
    4,   5,   5,   5,   5,   6,   6,   6,   6,   7,   7,   7,   7,   8,   8,
    8,   9,   9,   9,   10,  10,  10,  11,  11,  11,  12,  12,  13,  13,  13,
    14,  14,  15,  15,  16,  16,  17,  17,  18,  18,  19,  19,  20,  20,  21,
    21,  22,  22,  23,  24,  24,  25,  25,  26,  27,  27,  28,  29,  29,  30,
    31,  32,  32,  33,  34,  35,  35,  36,  37,  38,  39,  39,  40,  41,  42,
    43,  44,  45,  46,  47,  48,  49,  50,  50,  51,  52,  54,  55,  56,  57,
    58,  59,  60,  61,  62,  63,  64,  66,  67,  68,  69,  70,  72,  73,  74,
    75,  77,  78,  79,  81,  82,  83,  85,  86,  87,  89,  90,  92,  93,  95,
    96,  98,  99,  101, 102, 104, 105, 107, 109, 110, 112, 114, 115, 117, 119,
    120, 122, 124, 126, 127, 129, 131, 133, 135, 137, 138, 140, 142, 144, 146,
    148, 150, 152, 154, 156, 158, 160, 162, 164, 167, 169, 171, 173, 175, 177,
    180, 182, 184, 186, 189, 191, 193, 196, 198, 200, 203, 205, 208, 210, 213,
    215, 218, 220, 223, 225, 228, 231, 233, 236, 239, 241, 244, 247, 249, 252,
    255};

static void ws2812b_convert_frame(uint16_t *dst) {
  const uint32_t bitCount = WS2812B_NUMBER_OF_LEDS * 24u;

  if (dst == NULL) {
    return;
  }

  // Start with unused GPIO bits low in every word.
  for (uint32_t bitIndex = 0; bitIndex < bitCount; bitIndex++) {
    dst[bitIndex] = 0u;
  }

  for (uint32_t strip = 0; strip < WS2812_BUFFER_COUNT; strip++) {
    const WS2812_BufferItem *item = &ws2812b.item[strip];
    const uint8_t pin = item->channel;

    if (pin >= 16u || (WS2812B_PINS & (1u << pin)) == 0u) {
      continue;
    }

    const uint16_t pinMask = (uint16_t)(1u << pin);
    const uint32_t availableLeds =
        item->frameBufferPointer != NULL ? item->frameBufferSize / 3u : 0u;

    for (uint32_t led = 0; led < WS2812B_NUMBER_OF_LEDS; led++) {
      const uint32_t pixelOffset = led * 3u;
      const bool hasPixel = led < availableLeds;
      const uint8_t red =
          hasPixel ? gammaTable[item->frameBufferPointer[pixelOffset]]
                   : gammaTable[0];
      const uint8_t green =
          hasPixel ? gammaTable[item->frameBufferPointer[pixelOffset + 1u]]
                   : gammaTable[0];
      const uint8_t blue =
          hasPixel ? gammaTable[item->frameBufferPointer[pixelOffset + 2u]]
                   : gammaTable[0];
      const uint8_t channels[] = {green, red, blue};
      const uint32_t ledBitOffset = led * 24u;

      for (uint32_t channel = 0; channel < 3u; channel++) {
        const uint8_t value = channels[channel];
        const uint32_t channelBitOffset = ledBitOffset + channel * 8u;

        for (uint32_t bit = 0; bit < 8u; bit++) {
          const uint16_t invertedBit =
              (uint16_t)(((value >> (7u - bit)) & 1u) == 0u);
          dst[channelBitOffset + bit] |= (uint16_t)(invertedBit * pinMask);
        }
      }
    }
  }
}

static void ws2812b_gpio_init(void) {
  // Initialise the outputs low before enabling their output drivers.
  WS2812B_GPIO_CLK_ENABLE();
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  WS2812B_PORT->BSRR = (uint32_t)WS2812B_PINS << 16u;
  GPIO_InitStruct.Pin = WS2812B_PINS;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(WS2812B_PORT, &GPIO_InitStruct);

#if WS2812B_DEBUG_PINS
  __HAL_RCC_GPIOD_CLK_ENABLE();

  WS2812B_DBG_PORT->BSRR = (uint32_t)(WS2812B_DBG_CONV_PIN | WS2812B_DBG_TX_PIN)
                           << 16u;
  GPIO_InitStruct.Pin = WS2812B_DBG_CONV_PIN | WS2812B_DBG_TX_PIN;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(WS2812B_DBG_PORT, &GPIO_InitStruct);

  // Error LED. On the STM32U575 most of port G (including PG2) is supplied by
  // VDDIO2, which must be marked valid before the pins work. The PWR clock is
  // restored to its previous state afterwards.
  const bool pwrWasOff = __HAL_RCC_PWR_IS_CLK_DISABLED();
  if (pwrWasOff) {
    __HAL_RCC_PWR_CLK_ENABLE();
  }
  HAL_PWREx_EnableVddIO2();
  if (pwrWasOff) {
    __HAL_RCC_PWR_CLK_DISABLE();
  }

  WS2812B_DBG_ERR_CLK_ENABLE();
  WS2812B_DBG_ERR(0u);
  GPIO_InitStruct.Pin = WS2812B_DBG_ERR_PIN;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(WS2812B_DBG_ERR_PORT, &GPIO_InitStruct);
#endif
}

// WS2812B bit rate. One bit period is 1.25 us.
#define WS2812B_BIT_RATE_HZ 800000u

TIM_HandleTypeDef TIM1_handle;

// ARR value for the 800 kHz bit period (timer counts per bit minus one).
static uint32_t tim1_bit_arr;
// ARR value for the reset pulse (WS2812B_RESET_US in timer counts minus one).
static uint32_t tim1_reset_arr;

// TIM1 kernel clock. TIM1 sits on APB2. The timer clock is PCLK2 when the APB2
// prescaler is 1, otherwise 2 x PCLK2.
static uint32_t TIM1_get_clock(void) {
  const uint32_t pclk2 = HAL_RCC_GetPCLK2Freq();
  const uint32_t ppre2 = (RCC->CFGR2 & RCC_CFGR2_PPRE2) >> RCC_CFGR2_PPRE2_Pos;

  return ((ppre2 & 0x4u) != 0u) ? (pclk2 * 2u) : pclk2;
}

static void TIM1_init(void) {
  __HAL_RCC_TIM1_CLK_ENABLE();

  const uint32_t timClk = TIM1_get_clock();

  // The bit period must be an exact number of timer counts.
  if ((timClk % WS2812B_BIT_RATE_HZ) != 0u) {
    Error_Handler();
  }
  const uint32_t bitCounts = timClk / WS2812B_BIT_RATE_HZ;

  // Reset pulse in timer counts. TIM1 is a 16-bit timer without a prescaler
  // here, so the pulse must fit into ARR.
  const uint32_t resetCounts = (timClk / 1000000u) * WS2812B_RESET_US;
  if (resetCounts == 0u || resetCounts > 65536u) {
    Error_Handler();
  }

  tim1_bit_arr = bitCounts - 1u;
  tim1_reset_arr = resetCounts - 1u;

  // Compare points inside the bit period: CC1 at 10/36 (about 0.28) and CC2 at
  // 10/15 (about 0.67). At 160 MHz: 55 and 133 counts (0.34 us and 0.83 us).
  // To be tuned on the scope.
  const uint32_t cc1 = (10u * bitCounts) / 36u;
  const uint32_t cc2 = (10u * bitCounts) / 15u;

  TIM1_handle.Instance = TIM1;
  TIM1_handle.Init.Prescaler = 0u;
  TIM1_handle.Init.CounterMode = TIM_COUNTERMODE_UP;
  TIM1_handle.Init.Period = tim1_bit_arr;
  TIM1_handle.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  TIM1_handle.Init.RepetitionCounter = 0u;
  TIM1_handle.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_OC_Init(&TIM1_handle) != HAL_OK) {
    Error_Handler();
  }

  // CC1 and CC2 only generate DMA requests. Timing mode drives no pin, so the
  // main output enable (MOE) is not needed.
  TIM_OC_InitTypeDef oc = {0};
  oc.OCMode = TIM_OCMODE_TIMING;
  oc.OCPolarity = TIM_OCPOLARITY_HIGH;
  oc.OCNPolarity = TIM_OCNPOLARITY_HIGH;
  oc.OCFastMode = TIM_OCFAST_DISABLE;
  oc.OCIdleState = TIM_OCIDLESTATE_RESET;
  oc.OCNIdleState = TIM_OCNIDLESTATE_RESET;

  oc.Pulse = cc1;
  if (HAL_TIM_OC_ConfigChannel(&TIM1_handle, &oc, TIM_CHANNEL_1) != HAL_OK) {
    Error_Handler();
  }
  oc.Pulse = cc2;
  if (HAL_TIM_OC_ConfigChannel(&TIM1_handle, &oc, TIM_CHANNEL_2) != HAL_OK) {
    Error_Handler();
  }

  // The timer stays stopped until a frame is started.
  __HAL_TIM_DISABLE(&TIM1_handle);
  __HAL_TIM_CLEAR_FLAG(&TIM1_handle, TIM_FLAG_UPDATE);

  // The TIM17 HAL tick runs at priority 7 (TICK_INT_PRIORITY). The update
  // interrupt ends the reset pulse, so it must preempt the tick.
  HAL_NVIC_SetPriority(TIM1_UP_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(TIM1_UP_IRQn);
}

// Start the reset pulse (all strips low, no data). Precondition: the data phase
// is over and the TIM1 DMA requests (UDE, CC1DE, CC2DE) are already disabled,
// otherwise the update event below would trigger a DMA transfer.
static void TIM1_start_reset_pulse(void) {
  TIM1->CR1 &= ~TIM_CR1_CEN;

  // Long period for the reset pulse. The update event reloads ARR (ARR is not
  // preloaded) and clears CNT.
  TIM1->ARR = tim1_reset_arr;

  // Clear the stale UIF left by the data phase, generate the update event, and
  // wait until its UIF is visible before clearing it again. UG sets UIF a few
  // timer clocks after the EGR write. Clearing SR right after the write (as an
  // earlier version did) can happen before that, which leaves UIF set and fires
  // the interrupt as soon as UIE is enabled: the reset pulse is then skipped.
  // The wait is bounded, so an unexpected configuration cannot hang an ISR.
  TIM1->SR = ~TIM_SR_UIF;
  TIM1->EGR = TIM_EGR_UG;
  for (uint32_t i = 0u; i < 64u && (TIM1->SR & TIM_SR_UIF) == 0u; i++) {
  }
  TIM1->SR = ~TIM_SR_UIF;

  // The next update event is the end of the reset pulse.
  TIM1->DIER |= TIM_DIER_UIE;
  TIM1->CR1 |= TIM_CR1_CEN;
}

// One GPDMA1 channel per TIM1 request. Every bit period (1.25 us):
//   dmaUpdate: TIM1_UP  -> writes PINS to BSRR (low half): all strips high
//   dmaCC1:    TIM1_CH1 -> writes the next bit-buffer word to BSRR + 2 (high
//                          half): a 0 data bit (buffer bit set) pulls the
//                          strip low at T0H
//   dmaCC2:    TIM1_CH2 -> writes PINS to BSRR + 2: all strips low
// Only dmaCC2 has an interrupt (block transfer complete = end of the data
// phase).
DMA_HandleTypeDef dmaUpdate;
DMA_HandleTypeDef dmaCC1;
DMA_HandleTypeDef dmaCC2;

// Frame size in bytes. All channels use halfword transfers, so this is also
// the block size (BNDT) of each channel.
#define WS2812B_FRAME_BYTES ((uint32_t)sizeof(ws2812bDmaBitBuffer[0]))

// Constant source of the update and CC2 channels. It is deliberately not const
// so that it lives in SRAM and not in flash (no flash wait states or ICACHE
// misses on a request).
static uint16_t ws2812bPinsConst = (uint16_t)WS2812B_PINS;

// Interrupt sources of the channel that signals the end of the data phase.
#define WS2812B_DMA_IT_ALL                                                     \
  (DMA_IT_TC | DMA_IT_DTE | DMA_IT_ULE | DMA_IT_USE | DMA_IT_TO)

// Bits in ws2812b.dmaError
#define WS2812B_ERR_UPDATE (1u << 0) // update channel error or incomplete
#define WS2812B_ERR_CC1 (1u << 1)    // CC1 channel error or incomplete
#define WS2812B_ERR_CC2 (1u << 2)    // CC2 channel error (HAL error code)

// Record a DMA error and switch the red user LED on. The LED is a latch: the
// driver never switches it off, whereas ws2812b.dmaError is cleared for every
// new frame. Called from interrupts.
static void ws2812b_flag_error(uint32_t errorBits) {
  ws2812b.dmaError |= errorBits;
  WS2812B_DBG_ERR(1u);
}

// Configure one GPDMA channel: memory to peripheral, halfword to halfword,
// normal mode, one beat per hardware request, TC event at the end of the block,
// highest priority.
static void DMA_channel_init(DMA_HandleTypeDef *hdma,
                             DMA_Channel_TypeDef *instance, uint32_t request,
                             uint32_t srcInc) {
  hdma->Instance = instance;
  hdma->Init.Request = request;
  hdma->Init.BlkHWRequest = DMA_BREQ_SINGLE_BURST;
  hdma->Init.Direction = DMA_MEMORY_TO_PERIPH;
  hdma->Init.SrcInc = srcInc;
  hdma->Init.DestInc = DMA_DINC_FIXED;
  hdma->Init.SrcDataWidth = DMA_SRC_DATAWIDTH_HALFWORD;
  hdma->Init.DestDataWidth = DMA_DEST_DATAWIDTH_HALFWORD;
  hdma->Init.Priority = DMA_HIGH_PRIORITY;
  hdma->Init.SrcBurstLength = 1;
  hdma->Init.DestBurstLength = 1;
  // Port 0: SRAM source. Port 1: GPIO (AHB2) destination. Same choice as the
  // ST CubeU5 memory-to-peripheral examples (UART TX DMA on this board).
  hdma->Init.TransferAllocatedPort =
      DMA_SRC_ALLOCATED_PORT0 | DMA_DEST_ALLOCATED_PORT1;
  hdma->Init.TransferEventMode = DMA_TCEM_BLOCK_TRANSFER;
  hdma->Init.Mode = DMA_NORMAL;

  if (HAL_DMA_Init(hdma) != HAL_OK) {
    Error_Handler();
  }
}

static void DMA_init(void) {
  __HAL_RCC_GPDMA1_CLK_ENABLE();

  DMA_channel_init(&dmaUpdate, GPDMA1_Channel0, GPDMA1_REQUEST_TIM1_UP,
                   DMA_SINC_FIXED);
  DMA_channel_init(&dmaCC1, GPDMA1_Channel1, GPDMA1_REQUEST_TIM1_CH1,
                   DMA_SINC_INCREMENTED);
  DMA_channel_init(&dmaCC2, GPDMA1_Channel2, GPDMA1_REQUEST_TIM1_CH2,
                   DMA_SINC_FIXED);

  // HAL_DMA_Init() clears the callbacks while the handle is in the RESET
  // state, so they must be set after it.
  dmaCC2.XferCpltCallback = DMA_TransferCompleteHandler;
  dmaCC2.XferErrorCallback = DMA_TransferError;

  // Only the CC2 channel interrupts. Same priority as TIM1_UP (0), above the
  // TIM17 HAL tick (7).
  HAL_NVIC_SetPriority(GPDMA1_Channel2_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(GPDMA1_Channel2_IRQn);
}

// Arm one channel for one frame: block size, addresses, cleared flags and
// interrupt enables. The channel is not enabled here.
//
// HAL_DMA_Start()/HAL_DMA_Start_IT() are not used: they leave the handle
// locked and BUSY until the HAL IRQ handler, an abort or a poll runs. The
// update and CC1 channels have no interrupt, so they could not be started
// a second time.
static void DMA_channel_arm(DMA_HandleTypeDef *hdma, uint32_t src, uint32_t dst,
                            bool withInterrupt) {
  DMA_Channel_TypeDef *ch = hdma->Instance;

  hdma->ErrorCode = HAL_DMA_ERROR_NONE;

  MODIFY_REG(ch->CBR1, DMA_CBR1_BNDT, WS2812B_FRAME_BYTES & DMA_CBR1_BNDT);
  __HAL_DMA_CLEAR_FLAG(hdma,
                       DMA_FLAG_TC | DMA_FLAG_HT | DMA_FLAG_DTE | DMA_FLAG_ULE |
                           DMA_FLAG_USE | DMA_FLAG_SUSP | DMA_FLAG_TO);
  ch->CSAR = src;
  ch->CDAR = dst;

  // No half-transfer and no suspend interrupts on any channel.
  __HAL_DMA_DISABLE_IT(hdma, WS2812B_DMA_IT_ALL | DMA_IT_HT | DMA_IT_SUSP);
  if (withInterrupt) {
    __HAL_DMA_ENABLE_IT(hdma, WS2812B_DMA_IT_ALL);
  }
}

// End of the data phase (normal end, or after a DMA error): stop the timer,
// disable the DMA requests and the channels, drive all strips low and start the
// reset pulse. The reset pulse ends in TIM1_UP_IRQHandler().
static void WS2812B_end_data_phase(void) {
  // Stop timer
  TIM1->CR1 &= ~TIM_CR1_CEN;

  // Disable the DMA requests
  TIM1->DIER &= ~(TIM_DIER_UDE | TIM_DIER_CC1DE | TIM_DIER_CC2DE);

  // Disable DMA
  __HAL_DMA_DISABLE(&dmaUpdate);
  __HAL_DMA_DISABLE(&dmaCC1);
  __HAL_DMA_DISABLE(&dmaCC2);

  // All strips low
  WS2812B_PORT->BSRR = ((uint32_t)WS2812B_PINS) << 16;

  // Timer based reset pulse (see T6)
  TIM1_start_reset_pulse();
}

// Start the transmission of one converted frame. Precondition (ensured by
// ws2812b_handle()): no frame is in flight, i.e. the previous reset pulse is
// over, and bitBuffer is not written until transferComplete is set again.
static void WS2812_sendbuf(const uint16_t *bitBuffer) {
  // transmission complete flag
  ws2812b.transferComplete = 0;
  ws2812b.dmaError = 0;

  // clear all TIM1 flags
  __HAL_TIM_CLEAR_FLAG(&TIM1_handle,
                       TIM_FLAG_UPDATE | TIM_FLAG_CC1 | TIM_FLAG_CC2 |
                           TIM_FLAG_CC3 | TIM_FLAG_CC4);

  // Start sequence (the order matters, as on the F4):
  //   1. Re-arm all three channels. GPDMA normal mode consumes the addresses
  //      and the block size, so this is needed before every frame.
  //   2. Enable the DMA channels.
  //   3. Only then enable the TIM1 DMA requests (UDE, CC1DE, CC2DE). A request
  //      raised before its channel is enabled would be lost or misaligned.
  //   4. CNT = ARR, so the first count creates the first update event.
  //   5. Enable the timer.
  DMA_channel_arm(&dmaUpdate, (uint32_t)&ws2812bPinsConst,
                  (uint32_t)&WS2812B_PORT->BSRR, false);
  DMA_channel_arm(&dmaCC1, (uint32_t)bitBuffer,
                  (uint32_t)&WS2812B_PORT->BSRR + 2u, false);
  DMA_channel_arm(&dmaCC2, (uint32_t)&ws2812bPinsConst,
                  (uint32_t)&WS2812B_PORT->BSRR + 2u, true);

  __HAL_DMA_ENABLE(&dmaUpdate);
  __HAL_DMA_ENABLE(&dmaCC1);
  __HAL_DMA_ENABLE(&dmaCC2);

  TIM1->DIER |= TIM_DIER_UDE | TIM_DIER_CC1DE | TIM_DIER_CC2DE;

  TIM1->CNT = TIM1->ARR;

  WS2812B_DBG_TX(1u);
  __HAL_TIM_ENABLE(&TIM1_handle);
}

// DMA error on the CC2 channel (called from HAL_DMA_IRQHandler). The frame is
// lost; end it so that the reset pulse runs and transferComplete is set again
// instead of blocking the driver.
void DMA_TransferError(DMA_HandleTypeDef *DmaHandle) {
  (void)DmaHandle;

  ws2812b_flag_error(WS2812B_ERR_CC2);
  WS2812B_end_data_phase();
}

// Block transfer complete of the CC2 channel: the last bit has been sent.
void DMA_TransferCompleteHandler(DMA_HandleTypeDef *DmaHandle) {
  (void)DmaHandle;

  // The update and CC1 channels have no interrupt. Their blocks must already
  // be done (their last request comes before the last CC2 request). Flag a
  // frame in which one of them reported an error or did not finish.
  if (((dmaUpdate.Instance->CSR &
        (DMA_FLAG_DTE | DMA_FLAG_ULE | DMA_FLAG_USE)) != 0u) ||
      ((dmaUpdate.Instance->CBR1 & DMA_CBR1_BNDT) != 0u)) {
    ws2812b_flag_error(WS2812B_ERR_UPDATE);
  }
  if (((dmaCC1.Instance->CSR & (DMA_FLAG_DTE | DMA_FLAG_ULE | DMA_FLAG_USE)) !=
       0u) ||
      ((dmaCC1.Instance->CBR1 & DMA_CBR1_BNDT) != 0u)) {
    ws2812b_flag_error(WS2812B_ERR_CC1);
  }

  WS2812B_end_data_phase();
}

void GPDMA1_Channel2_IRQHandler(void) {
  // Checks the interrupt, clears the flags and calls the callbacks
  HAL_DMA_IRQHandler(&dmaCC2);
}

// End of the reset pulse: the frame is finished. The driver owns this handler
// and does not use HAL_TIM_PeriodElapsedCallback(), which main.c uses for the
// TIM17 HAL tick.
void TIM1_UP_IRQHandler(void) {
  // Only the update event is enabled as an interrupt source.
  TIM1->SR = ~TIM_SR_UIF;

  // Stop the timer and disable the update interrupt
  TIM1->CR1 &= ~TIM_CR1_CEN;
  TIM1->DIER &= ~TIM_DIER_UIE;

  // Set back the 1.25 us bit period. The update event reloads ARR immediately.
  TIM1->ARR = tim1_bit_arr;
  TIM1->EGR = TIM_EGR_UG;
  TIM1->SR = ~TIM_SR_UIF;

  // set transfer_complete flag
  WS2812B_DBG_TX(0u);
  ws2812b.transferComplete = 1;
}

// Frame state machine (double buffering).
//
//   idle --startTransfer--> converted --transferComplete--> in flight --+
//    ^                          |  ^                                      |
//    |                          |  +--- startTransfer: convert again      |
//    |                          |       (newer frame replaces the queued) |
//    +--------------------------+<----- end of reset pulse (ISR) ---------+
//
// backIndex is the buffer the CPU fills. The buffer with the other index is the
// one the DMA reads (or read last). backIndex and backReady are only touched
// from ws2812b_handle(), never from an interrupt.
static uint8_t backIndex;
static bool backReady; // back buffer holds a converted frame, not sent yet

void ws2812b_init() {
  backIndex = 0u;
  backReady = false;
  ws2812b.startTransfer = 0u;
  ws2812b.dmaError = 0u;

  ws2812b_gpio_init();

  DMA_init();
  TIM1_init();

  // Need to start the first transfer
  ws2812b.transferComplete = 1u;
}

// Call this from the main loop on every iteration. It does not block.
//
// 1. startTransfer set: the framebuffers are converted into the back buffer.
//    This is safe while a frame is in flight, because the DMA only reads the
//    other buffer. The framebuffers are free again right after the conversion
//    (startTransfer is cleared there). A frame that is still queued is
//    replaced.
// 2. A converted frame is waiting and no frame is in flight (transferComplete,
//    set at the end of the reset pulse): swap the buffers and start the DMA.
//    The buffer that was just sent becomes the new back buffer. That is safe,
//    because transferComplete means that the DMA has finished with it.
void ws2812b_handle() {
  if (ws2812b.startTransfer) {
    WS2812B_DBG_CONV(1u);
    ws2812b_convert_frame(ws2812bDmaBitBuffer[backIndex]);
    WS2812B_DBG_CONV(0u);
    backReady = true;
    ws2812b.startTransfer = 0u;
  }

  if (backReady && ws2812b.transferComplete) {
    const uint16_t *frame = ws2812bDmaBitBuffer[backIndex];

    backIndex ^= 1u;
    backReady = false;
    WS2812_sendbuf(frame);
  }
}
