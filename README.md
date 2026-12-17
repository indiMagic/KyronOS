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

| Place | Pod | What it does |
|---|---|---|
| 0 | `calculator` | Four-function calculator |
| 1 | `bricks` (Brick Burst) | Paddle-and-ball game; slide a finger to move the paddle |
| 2 | `trail` (Neon Trail) | Growing-trail game; tap to the side you want to turn to |
| 3 | `paint` | Finger painting with colours and brush sizes |
| 4 | `stopwatch` | Stopwatch with a sweep dial and lap times |
| 5 | `tictac` (Tic Tac Toe) | Play crosses against the board |
| 6 | `memory` (Memory Match) | Find the nine pairs of cards |
| 7 | `stars` (Star Dodge) | Slide to fly between rocks and catch stars |

`hello`, `badread`, `spin` and `overflow` are test Pods. All eight places are taken by the apps, so a
test Pod shares places 4 to 7: installing one (`.\install-pod.ps1 -Pods badread` from PowerShell)
replaces the app in its place until that app is installed again.

The apps draw with `sdk/gfx/pg.h` (gradients, smooth shapes, own line font): a Pod draws a whole
frame in its own RAM and hands it to the kernel with one `kg_blit` call.

## State

| Working | Not built yet |
|---|---|
| Kernel on FreeRTOS, MPU sandbox, watchdog | Running two Pods at once |
| SDRAM, 800x480 display, touch | `kyron.cfg`, pin manager, Settings Pod |
| Pods stored in and executed from QSPI flash | LittleFS file system, Pod data storage |
| Home screen and Home button | Kyron Import, signing, permissions |
| Native ARM Pods, KGate calls to log, sleep, draw, copy a frame and read touch | WebAssembly (WAMR) Pods |
| | KyBoot, updates, ESP32-S3 port |

## Layout

`kernel/`, `services/`, `include/kyron/` hold no hardware code. `ports/stm32h747-disco/` holds the
drivers. `sdk/` and `pods/` build apps. `tools/` and `tests/` run on the PC.
