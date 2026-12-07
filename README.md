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

For normal operation, run **STM32: Flash Release (ST-LINK)**. It builds the
optimized Release firmware first, programs the ELF over SWD, verifies it, and
resets the target. Use **STM32: Flash Debug (ST-LINK)** when debugging is needed.
Alternatively, open STM32CubeProgrammer and connect using ST-LINK/SWD.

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
configured 300 us reset interval. At the current 160 MHz TIM1 clock, the
16-bit timer supports reset intervals up to 409 us; larger `WS2812B_RESET_US`
values cause initialization to enter `Error_Handler()`. The driver is
non-blocking and reports DMA errors in `ws2812b.dmaError`; an error also latches
the red user LED on.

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
| 12 LEDs per strip, PD7 high (Debug) | about 660 us |
| 320 LEDs configured, PD6 conversion (Release) | 3.390 ms |
| 320 LEDs configured, PD7 high (Release) | 9.765 ms (+/- 0.005 ms) |
| 320 LEDs configured, PD7 period | about 10.851 ms |

### Differences from the original STM32F4 driver

The timer and DMA scheme is the same as in the original driver: on every bit,
TIM1 update, CC1 and CC2 trigger three DMA transfers to the GPIO BSRR register.
The way the bit data reaches the DMA is different. The U5 port trades RAM for
fewer interrupts.

| Aspect | Original F4 driver | This U5 port |
| --- | --- | --- |
| Bit buffer | 2 LEDs (48 halfwords, 96 bytes), independent of the LED count | Two full frames, `2 x 24 x WS2812B_NUMBER_OF_LEDS` halfwords: 1,152 bytes at 12 LEDs, 30,720 bytes at 320 LEDs |
| DMA mode | Circular, refilled during transmission | Normal mode, the whole frame is sent as one block and re-armed per frame |
| Interrupts per frame | Half- and full-transfer interrupt for every LED (one every 30 us, 320 per frame at 320 LEDs) | One CC2 transfer-complete interrupt and one TIM1 update interrupt (end of reset) |
| Where the conversion runs | In the DMA interrupt, one LED per interrupt, with a 30 us deadline | In the main loop (`ws2812b_handle()`), no deadline; it overlaps the transmission of the previous frame |
| Conversion code | Bit-banding (`SETPIX_4`), Cortex-M4 only | Portable loop; the Cortex-M33 has no bit-banding |
| Application framebuffers | Read during the whole transmission; must not change until `transferComplete` | Free again as soon as the frame is converted (`startTransfer` cleared) |
| End of frame | Extra zero pixel because the circular DMA does not stop at the last bit | Exact block length; CC2 transfer complete marks the last bit |
| Reset pulse | About 50 us | `WS2812B_RESET_US`, default 300 us (newer WS2812B parts need more than 280 us) |
| LED count | Multiples of two | Any count up to 1,365 (GPDMA block-size limit, checked at compile time) |
| Short framebuffers | Wrap around (modulo) | Missing LEDs are sent black |
| DMA errors | Empty callback | `ws2812b.dmaError` bits, red LED latched on, frame ended cleanly |

Consequences of the full-frame buffer:

- RAM grows linearly with the LED count: 48 bytes per LED for the two bit
  buffers (24 halfwords per buffer), on top of the 3 bytes per LED and strip in
  the application framebuffers.
- The interrupt load no longer depends on the LED count, and no interrupt has
  a hard per-LED deadline. In Release, converting 4 x 320 LEDs takes about
  3.4 ms in the main loop.
- The Debug build (`-O0`) converts at about 36 us per LED, which is slower
  than the 30 us per LED on the wire. With the full-frame buffer this only
  lowers the frame rate. A per-LED refill scheme like the F4 one would not keep
  up in Debug.

### Attribution and license

The WS2812B driver is adapted from Martin Hubacek's WS2812B CPU- and
memory-efficient library (2016). The original attribution and MIT license
notice are retained in the driver source files. The full MIT license is in
`LICENSE`; the copyright notice there includes both this project's copyright
and Martin Hubacek's original-driver copyright.
