# WS2812_STM32U5

WS2812 LED driver for STM32U5 microcontrollers, targeting the NUCLEO-U575ZI-Q.

## VS Code setup (Windows)

Install STM32CubeCLT with CMake, Ninja, GNU Arm Embedded tools, STM32CubeProgrammer,
and ST-LINK GDB Server. Open this folder in VS Code and install the recommended
extensions when prompted (CMake Tools, Cortex-Debug, and C/C++). The workspace
settings default to `C:/ST/STM32CubeCLT_1.22.0`; change `stm32.cubeCLTPath` in
`.vscode/settings.json` if CubeCLT is installed elsewhere.

Connect the Nucleo board to the PC over its ST-LINK USB connector. The onboard
probe handles SWD programming and debugging; no external debugger is required.

## Build

- Run **Terminal: Run Build Task** or select **STM32: Build Debug** to configure
  and compile a debug build with symbols. The ELF is written to
  `build/Debug/WS2812_STM32U5.elf`.
- Select **STM32: Build Release** from the task picker for an optimized release
  build in `build/Release/`.

The CMake Debug and Release presets are also available directly from CMake Tools.

## Flash

Run the **STM32: Flash Debug (ST-LINK)** task. It builds Debug first, programs the
ELF over SWD, verifies it, and resets the target. Alternatively, open STM32CubeProgrammer
and connect using ST-LINK/SWD.

## Debug

Choose **STM32U575: Debug via ST-LINK** in Run and Debug and press F5. The
configuration rebuilds Debug, starts ST-LINK GDB Server, loads the ELF, and runs
to `main`. Set breakpoints in the C sources as usual.

If the board is not detected, check the USB cable/connector, install the ST-LINK
USB driver if prompted, and close other applications that may already be using
the probe. The Debug configuration uses SWD and the STM32U575ZITxQ target.

## WS2812B driver

The driver demo sends four strips in parallel using GPIOC BSRR and TIM1/GPDMA1. The
default is 320 LEDs per strip.

### Driver operation

TIM1 generates the 800 kHz bit timing. Three GPDMA1 channels, triggered by
TIM1 update, compare 1, and compare 2 events, write GPIOC BSRR halfwords to
set and clear the four data pins in parallel. The CPU converts each RGB frame
to WS2812B GRB bit data in a double buffer; DMA sends one buffer while the CPU
can prepare the next. After the last bit, TIM1 holds all outputs low for the
configured 300 us reset interval. The driver is non-blocking and reports DMA
errors in `ws2812b.dmaError`; an error also latches the red user LED on.

### Pinout

| Function | MCU pin | NUCLEO-U575ZI-Q connector |
| --- | --- | --- |
| Strip 1 data | PC8 | CN8 pin 2 (D43) |
| Strip 2 data | PC9 | CN8 pin 4 (D44) |
| Strip 3 data | PC10 | CN8 pin 6 (D45) |
| Strip 4 data | PC11 | CN8 pin 8 (D46) |
| Conversion debug | PD6 | CN9 pin 4 (D52) |
| Transfer/reset debug | PD7 | CN9 pin 2 (D51) |
| DMA error indicator | PG2 | Red user LED LD3 (on board) |

The red user LED latches on if the driver reports a DMA error. Reset the board
to clear it. The driver drives PG2 directly, like PD6 and PD7, and enables
VDDIO2 for port G itself. `WS2812B_DEBUG_PINS` controls all three indicator
pins: set it to `0` to disable them. The error pin can be moved with
`WS2812B_DBG_ERR_PORT`, `WS2812B_DBG_ERR_PIN` and
`WS2812B_DBG_ERR_CLK_ENABLE()`. Do not configure the driver pins for another
peripheral while the driver is active.

### LED count and effects

Change `WS2812B_NUMBER_OF_LEDS` in `Core/Inc/ws2812b.h` to set the number of
LEDs on each strip. It defaults to 320 and can also be overridden by a compiler
definition. The compile-time assertion checks that the halfword DMA frame fits
in the GPDMA block-size limit. The current effects assign a rainbow to strips
1 and 3, and fading white dots to strips 2 and 4. RGB application buffers are
converted to the WS2812B GRB wire order by the driver.

Set `WS2812B_DEBUG_PINS` to `0` in `Core/Inc/ws2812b.h` to disable PD6, PD7, and
the PG2 DMA error LED. With debug pins enabled, PD6 is high during frame
conversion; PD7 spans data transmission and the timer reset interval.

### Timing measured on the NUCLEO-U575ZI-Q

Scope results (2026-12-04; MSI-derived clock, about 1.1% fast):

| Test | Result |
| --- | --- |
| Bit period | 1.240 us (nominal 1.25 us) |
| T0H / T1H | Reported in tolerance; exact cursor readings not retained |
| 12 LEDs per strip, PD6 conversion (Debug / Release) | about 430 us / 126 us |
| 12 LEDs per strip, PD7 high (Release) | about 660 us |
| 320 LEDs configured, PD6 conversion (Release) | 3.390 ms |
| 320 LEDs configured, PD7 high (Release) | 9.765 ms (+/- 0.005 ms) |
| 320 LEDs configured, PD7 period | about 10.851 ms |

### Attribution and license

The WS2812B driver is adapted from Martin Hubacek's WS2812B CPU- and
memory-efficient library (2016). The original attribution and MIT license
notice are retained in the driver source files. The full MIT license is in
`LICENSE`; the copyright notice there includes both this project's copyright
and Martin Hubacek's original-driver copyright.
