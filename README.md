# KyronOS

A small operating system for microcontrollers: hardware drivers in the firmware, a FreeRTOS-based
kernel, and sandboxed apps (Pods) shown as icons on a Home screen. Specification:
[docs/KyronOS_SRS.pdf](docs/KyronOS_SRS.pdf). Only the STM32H747I-DISCO port is being built.

## Run it

Needs Arm GNU Toolchain, CMake, Ninja, Python 3 and STM32CubeProgrammer. The firmware runs from
RAM and leaves internal flash alone, so a reset brings back whatever was on the board before.
Pods are installed into external QSPI flash and stay there.

In VS Code, Terminal > Run Task:

1. `STM32: install Pods into QSPI flash` (only when a Pod changes)
2. `STM32: serial log`
3. `STM32: load into RAM and run`, then tap an icon on the board

Without touching the screen, send `tap X Y` over the serial port.

## Pods

Each Pod in `pods/<name>` has a 96x96 `icon.png`, its own place in QSPI flash, and its own stack
and heap sizes (`kyron_add_pod` in its `CMakeLists.txt`). Its code runs from flash; only the stack,
variables and heap use RAM, and that RAM is erased when the Pod ends for any reason.

## State

| Working | Not built yet |
|---|---|
| Kernel on FreeRTOS, MPU sandbox, watchdog | Running two Pods at once |
| SDRAM, 800x480 display, touch | `kyron.cfg`, pin manager, Settings Pod |
| Pods stored in and executed from QSPI flash | LittleFS file system, Pod data storage |
| Home screen and Home button | Kyron Import, signing, permissions |
| Native ARM Pods, KGate calls to log, sleep and draw | WebAssembly (WAMR) Pods |
| | KyBoot, updates, ESP32-S3 port |

## Layout

`kernel/`, `services/`, `include/kyron/` hold no hardware code. `ports/stm32h747-disco/` holds the
drivers. `sdk/` and `pods/` build apps. `tools/` and `tests/` run on the PC.
