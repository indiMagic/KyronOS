# KyronOS

A small operating system for microcontrollers: hardware drivers in the firmware, a FreeRTOS-based
kernel, and sandboxed apps (Pods) shown as icons on a Home screen. Specification:
[docs/KyronOS_SRS.pdf](docs/KyronOS_SRS.pdf). Only the STM32H747I-DISCO port is being built.

## Run it

Needs Arm GNU Toolchain, CMake, Ninja, Python 3 and STM32CubeProgrammer. The firmware runs from
RAM and does not write flash, so a reset brings back whatever was on the board before.

In VS Code, Terminal > Run Task:

1. `STM32: serial log`
2. `STM32: load into RAM and run`
3. `STM32: push hello Pod`, then tap the icon on the board

Other Pods: build in `pods/<name>`, then `ports/stm32h747-disco/push-pod.ps1 -Pod <name> -Place 1`.
Without touching the screen, send `tap X Y` over the serial port.

## State

| Working | Not built yet |
|---|---|
| Kernel on FreeRTOS, MPU sandbox, watchdog | QSPI flash storage (Pods are lost at reset) |
| SDRAM, 800x480 display, touch | `kyron.cfg`, pin manager, Settings Pod |
| Home screen and Home button | Kyron Import, signing, permissions |
| Native ARM Pods, KGate calls to log, sleep and draw | WebAssembly (WAMR) Pods |
| | KyBoot, updates, ESP32-S3 port |

## Layout

`kernel/`, `services/`, `include/kyron/` hold no hardware code. `ports/stm32h747-disco/` holds the
drivers. `sdk/` and `pods/` build apps. `tools/` and `tests/` run on the PC.
