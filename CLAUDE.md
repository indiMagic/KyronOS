# EmbrinOS — instructions for Claude

EmbrinOS is a lightweight operating system for microcontrollers. Hardware drivers live in the firmware (internal flash) and are switched on or off at boot by `embrin.cfg` on external flash. Apps ("Pods") are installed on external flash, shown as icons on a home screen, and run one at a time in a sandbox.

The full specification is `docs/KyronOS_SRS.pdf` (KY-SRS-001 v2.0). Requirement IDs such as `CFG-04` refer to it. The system was called KyronOS before; the SRS still uses that name (and `kyron.cfg`). When a task names an ID, read that section first.

Every document and the start-up screen follow `docs/BRANDING.md` (logo, cover page, author and company). Build the PDFs with `python tools/make-docs.py`, the logo files with `python tools/make-logo.py`.

## Architecture rules (never break these)

1. **Three layers: hardware -> kernel -> user programs.**
   - `hardware/<board>/` holds ALL hardware-specific code: drivers, pin map, CPU hooks, linker files, vendor SDK use.
   - `kernel/` is identical for every board. It must not include vendor headers (`stm32h7xx*.h`, `esp_*.h`, `driver/*.h`) or touch registers. It calls only the driver interface in `kernel/include/embrin/`.
   - Pods talk only to the kernel through KGate.
2. **The kernel is built on FreeRTOS** through a thin OS abstraction in `kernel/os/`. On ESP32-S3 this is ESP-IDF's FreeRTOS (Wi-Fi/BLE need it).
3. **The driver interface and the KGate API are versioned and append-only.** Never change or remove an existing function. Add new ones at the end and bump the minor version.
4. **Disabled drivers use zero RAM.** A driver allocates buffers, tasks and DMA only in its start function, never statically.
5. **Pin ownership goes through the pin manager.** No driver configures a pin it was not granted.
6. **Core drivers** (external flash, display, touch) always start before `embrin.cfg` is read and can never be disabled.
7. **Only the Settings Pod writes `embrin.cfg`.** Writes go to the second copy and then switch over (two copies plus checksum).
8. **No fixed addresses in the kernel.** Framebuffers, Pod slots and heaps come from the port's memory map.

## Boards

| | STM32H747I-DISCO | Waveshare ESP32-S3-Touch-LCD-4.3 |
|---|---|---|
| Hardware folder | `hardware/stm32h747-disco/` | `hardware/esp32s3-lcd43/` |
| CPU | Cortex-M7 (+ Cortex-M4, halted until released) | Xtensa LX7 dual-core |
| External RAM | 32 MB SDRAM via FMC | 8 MB PSRAM |
| External flash | 2 x 512 Mbit QSPI NOR | shared 16 MB chip, LittleFS partition |
| Display | MIPI DSI module MB1166: NT35510 (rev A09) or OTM8009A | 800x480 RGB, ST7262 |
| Touch | on the LCD module (I2C) | GT911 (I2C) |
| Pod isolation | MPU (native Pods) and WAMR | WAMR (WebAssembly) only |
| Build | CMake + arm-none-eabi-gcc | ESP-IDF v5.x (`idf.py`) |

## Pod memory layout

`docs/POD_STRUCTURE.md` is the standard: image in QSPI flash, RAM in internal AXI SRAM, drawing frame in SDRAM, both wiped for every Pod. Follow it, and update it with any change to the layout or header.

## Known pitfalls

- **STM32 SDRAM is execute-never in the default Cortex-M7 memory map.** A native Pod slot in SDRAM needs an MPU region that allows execution (POD-06).
- **STM32 D-cache:** every DMA buffer is either non-cacheable or explicitly cleaned or invalidated (GFX-06). Most "random pixel" bugs come from this.
- **STM32 display:** support both NT35510 and OTM8009A. Select by `embrin.cfg` (`panel = auto`) or detect at boot (DRV-02).
- **ESP32-S3 display:** use the RGB driver's bounce-buffer mode with buffers in internal SRAM (GFX-04). Flash writes can make the display drift, so show a static progress screen during installs, updates and config saves (GFX-05).
- **ESP32-S3 PSRAM bandwidth** is shared between the CPU and display DMA. Keep heavy copying out of the frame loop.

## How to work

1. **Plan first.** For anything bigger than a small fix, propose a short plan listing the files and requirement IDs before writing code. Wait for approval.
2. **One requirement group per task**, e.g. "CFG-01 to CFG-06". Do not implement unrelated features.
3. **Test kernel code on the PC first** (`tests/`, host build), then on both boards.
4. **Every change to `kernel/` must still build for both ports.**
5. **Commit messages start with the requirement IDs**, e.g. `CFG-04: two-copy config storage`.
6. **You cannot see the hardware.** Ask for UART logs, screen descriptions or photos when behaviour on a board matters, and add clear log lines to help with that.
7. **Prefer small, readable C (C11).** Use no dynamic allocation in interrupt handlers. Every public function in `kernel/include/embrin/` gets a one-line comment.
8. **Do not add third-party libraries** beyond FreeRTOS, WAMR, LittleFS, micro-ecc (Pod signatures) and the ST USB Host library (STM32 port only) without asking.

## Repository layout

```
hardware/<board>/  all device drivers, pin map, CPU hooks, linker files, vendor SDK, board scripts
kernel/            identical core (no vendor headers)
  services/        home, manage (the Menu), graphics, storage, kgate, sign, config
  include/embrin/   driver interface + KGate API + Pod header
user/              everything written on top of the OS
  pods/            apps
  sdk/             Pod SDK: linker script, start-up, drawing library
  kpod/            built .kpod files, ready to install (not in git)
third_party/       FreeRTOS, ST-independent libraries, fonts
tools/             PC tools (Python)
tests/             host unit tests
docs/              KyronOS_SRS.pdf, guide, Pod structure
```

The SRS may still say `ports/`, `services/`, `sdk/` and `pods/`: these are now `hardware/`,
`kernel/services/`, `user/sdk/` and `user/pods/`.

## Commands

Fill these in as the build is created and keep them up to date:

- STM32 build (in `hardware/stm32h747-disco`): `cmake --preset debug`, then `cmake --build --preset debug`
- STM32 load and run from RAM: `hardware/stm32h747-disco/run-ram.ps1`; serial log: `monitor.ps1`. Do not write flash or option bytes without asking: the board has existing firmware in both banks.
- STM32 run in place from internal flash (current way to start at power-up): `hardware/stm32h747-disco/flash-xip.ps1 [-Build]` builds the `xip` preset (linker `stm32h747_cm7_flash.ld`, code at `0x08000000`, 1.75 MB), writes it only if that area is blank or holds an earlier XIP image, and sets BOOT_CM7_ADD0 to `0x08000000`. The factory firmware was erased on request (backup `KyronOS-board-backup/flash-2MB.bin`). The older copy-to-RAM image at `0x081C0000` stays as a fallback: `flash.ps1` boots it again.
- STM32 start at power-up: `hardware/stm32h747-disco/flash.ps1` writes EmbrinOS to `0x081C0000` and sets BOOT_CM7_ADD0 there and BCM4=0 (`-Undo` restores `0x08000000` and BCM4=1).
- ESP32-S3 build, flash and monitor: _TBD (`idf.py` in `hardware/esp32s3-lcd43`)_
- Host tests: `python -m unittest discover tests`, and compile and run `tests/test_pod_image.c`, `tests/test_graphics.c`, `tests/test_sign.c` and `tests/test_files.c` (commands at the top of each file)
- Settings: edit `hardware/stm32h747-disco/embrin.cfg`, then `write-config.ps1` (writes the older of two copies in the settings area). Config host test: `tests/test_config.c`.
- Movies: `python tools/movie.py video.mp4` (needs ffmpeg) makes a `.emv` file (JPEG pictures and 48 kHz sound) for the Movies Pod; copy it to an SD card or USB drive. Motion JPEG `.avi` files (PCM sound) play as they are. The Pod skips by 10 s, jumps on the progress bar and has a full screen mode (`kg_screen_full`, KGate 0.8). Code: `kernel/services/media/`, `audio.c`, `jpeg.c`; host tests `tests/test_media.c`, `tests/test_movie.py`.
- Ethernet: `ethernet = on` in embrin.cfg (excludes `mic`: both use PC1). lwIP in `third_party/lwip` (approved), driver `hardware/stm32h747-disco/src/ethernet.c`, `kg_net_status` (KGate 0.9). The board only wires PC1 to the PHY after the SB8/SB21 solder-bridge change (UM2411 table 6); without them the driver runs unmanaged. Sockets, DNS and the clock (`kg_sock`, `kg_random`, KGate 0.10): `hardware/stm32h747-disco/src/netsock.c`. TLS lives in the app, not the kernel: mbedTLS 3.6.2 in `third_party/mbedtls` (approved) is used only by `user/pods/azure`.
- Azure IoT: hub `embrinos-iot-hub`, device `stm32h747-disco`, X.509 sign-in (the subscription forbids shared keys). Certificate and key are in `~/.embrinos/azure/`, never in the repository; `tools/azure-certs.py` embeds them at build time. `python tools/azure-watch.py` shows the state; `... send "text"` sends a message to the board.
- Pod signing: `python tools/kpod-sign.py keygen` once; Pod builds then sign automatically. The private key is `~/.embrinos/signing-key.pem`; never put it in the repository. The Menu installs only signed files.
- Build and install Pods into QSPI flash: `hardware/stm32h747-disco/install-pod.ps1 [-Pods hello]`. It only writes flash blocks that are blank or hold the Pod being replaced.

## File system

LittleFS 2.9.3 (`third_party/littlefs`), QSPI layout: Pods 101 MB from `0x90000000` (one Pod up to 96 MB), then 26 MB general storage at `0x96500000`, then 1 MB settings at `0x97F00000`. The storage is (`/system`, `/data/<pod>`, `/media`, log in `/system/log.txt`). It is made at first use, and only if the area is blank. Code: `kernel/services/storage/files.c`; host test with power cuts: `tests/test_files.c`.

## Current milestone

STM32 only for now (no ESP32-S3 work). Kernel, SDRAM, display, touch, Home run in place from internal flash (flash-xip.ps1) or from RAM (run-ram.ps1); Ethernet with TCP sockets (KGate 0.10) and the Azure IoT app (TLS in the app) work. Pods execute from QSPI flash; a full QSPI backup is beside the repo. embrin.cfg is read from two raw flash copies (not yet a file in LittleFS), with pin ownership and header-pin drivers. Pods can keep files (LittleFS, KGate 0.6); embrin.cfg and Pods are not yet files in it. Update this line as milestones complete (SRS section 9.4).
