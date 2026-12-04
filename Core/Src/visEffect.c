/*

  WS2812B CPU and memory efficient library

  Date: 28.9.2016

  Author: Martin Hubacek
                  http://www.martinhubacek.cz
                  @hubmartin

  Licence: MIT License

*/

#include <stdint.h>
#include <stdbool.h>

#include "main.h"
#include "stm32u5xx_hal.h"
#include "ws2812b.h"
#include <stdlib.h>

// RGB Framebuffers
static uint8_t frameBuffer[3u * WS2812B_NUMBER_OF_LEDS];
static uint8_t frameBuffer2[3u * WS2812B_NUMBER_OF_LEDS];

// T14 colour check (temporary): 1 = strip 1 red, strip 2 green, strip 3 blue,
// strip 4 rainbow. Set to 0 for the normal rainbow/dots effects.
#define VIS_COLOR_TEST 0

#if VIS_COLOR_TEST
static uint8_t frameBufferSolid[3][3u * WS2812B_NUMBER_OF_LEDS];
#endif

// Helper defines
#define newColor(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (b))
#define Red(c) ((uint8_t)((c >> 16) & 0xFF))
#define Green(c) ((uint8_t)((c >> 8) & 0xFF))
#define Blue(c) ((uint8_t)(c & 0xFF))

uint32_t Wheel(uint8_t WheelPos) {
  WheelPos = 255 - WheelPos;
  if (WheelPos < 85) {
    return newColor(255 - WheelPos * 3, 0, WheelPos * 3);
  }
  if (WheelPos < 170) {
    WheelPos -= 85;
    return newColor(0, WheelPos * 3, 255 - WheelPos * 3);
  }
  WheelPos -= 170;
  return newColor(WheelPos * 3, 255 - WheelPos * 3, 0);
}

void visRainbow(uint8_t *frameBuffer, uint32_t frameBufferSize,
                uint32_t effectLength) {
  uint32_t i;
  static uint8_t x = 0;

  x += 1;

  if (x == 256 * 5)
    x = 0;

  for (i = 0; i < frameBufferSize / 3; i++) {
    uint32_t color = Wheel(((i * 256) / effectLength + x) & 0xFF);

    frameBuffer[i * 3 + 0] = Red(color);
    frameBuffer[i * 3 + 1] = Green(color);
    frameBuffer[i * 3 + 2] = Blue(color);
  }
}

void visDots(uint8_t *frameBuffer, uint32_t frameBufferSize, uint32_t random,
             uint32_t fadeOutFactor) {
  uint32_t i;

  for (i = 0; i < frameBufferSize / 3; i++) {

    if (rand() % random == 0) {
      frameBuffer[i * 3 + 0] = 255;
      frameBuffer[i * 3 + 1] = 255;
      frameBuffer[i * 3 + 2] = 255;
    }

    if (frameBuffer[i * 3 + 0] > fadeOutFactor)
      frameBuffer[i * 3 + 0] -= frameBuffer[i * 3 + 0] / fadeOutFactor;
    else
      frameBuffer[i * 3 + 0] = 0;

    if (frameBuffer[i * 3 + 1] > fadeOutFactor)
      frameBuffer[i * 3 + 1] -= frameBuffer[i * 3 + 1] / fadeOutFactor;
    else
      frameBuffer[i * 3 + 1] = 0;

    if (frameBuffer[i * 3 + 2] > fadeOutFactor)
      frameBuffer[i * 3 + 2] -= frameBuffer[i * 3 + 2] / fadeOutFactor;
    else
      frameBuffer[i * 3 + 2] = 0;
  }
}

// Animate effects
static bool visHandle2(void) {
  static uint32_t timestamp;
  const uint32_t now = HAL_GetTick();

  if (now - timestamp > 10u) {
    timestamp = now;

    // Animate next frame, each effect into each output RGB framebuffer
    visRainbow(frameBuffer, sizeof(frameBuffer), WS2812B_NUMBER_OF_LEDS);
    visDots(frameBuffer2, sizeof(frameBuffer2), 50, 40);
    return true;
  }

  return false;
}

void visInit() {
  for (uint32_t i = 0u; i < WS2812_BUFFER_COUNT; i++) {
    const uint8_t channel = (uint8_t)(8u + i);

    if (channel >= 16u || (((uint32_t)1u << channel) & WS2812B_PINS) == 0u) {
      Error_Handler();
      return;
    }

    ws2812b.item[i].channel = channel;

#if VIS_COLOR_TEST
    if (i < 3u) {
      // Framebuffer byte order is R, G, B: byte i of every LED is 255.
      for (uint32_t j = 0u; j < WS2812B_NUMBER_OF_LEDS; j++) {
        frameBufferSolid[i][j * 3u + i] = 255u;
      }
      ws2812b.item[i].frameBufferPointer = frameBufferSolid[i];
      ws2812b.item[i].frameBufferSize = sizeof(frameBufferSolid[i]);
    } else {
      ws2812b.item[i].frameBufferPointer = frameBuffer;
      ws2812b.item[i].frameBufferSize = sizeof(frameBuffer);
    }
#else
    // Even strips use the rainbow; odd strips use the dots.
    if ((i % 2u) == 0u) {
      ws2812b.item[i].frameBufferPointer = frameBuffer;
      ws2812b.item[i].frameBufferSize = sizeof(frameBuffer);
    } else {
      ws2812b.item[i].frameBufferPointer = frameBuffer2;
      ws2812b.item[i].frameBufferSize = sizeof(frameBuffer2);
    }
#endif
  }

  ws2812b_init();
}

void visHandle() {
  // T8 consumes startTransfer during conversion. Do not overwrite application
  // framebuffers until that flag is cleared, but keep the driver state machine
  // running on every call so queued frames start as soon as the bus is idle.
  if (ws2812b.startTransfer == 0u && visHandle2()) {
    ws2812b.startTransfer = 1;
  }

  ws2812b_handle();
}
