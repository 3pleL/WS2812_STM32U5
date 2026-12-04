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
