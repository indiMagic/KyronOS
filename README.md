<img src="docs/brand/logo-horizontal.png" alt="EmbrinOS" width="340">

# EmbrinOS

Indeep Sidhu · Codewave Labs, Canada · indeep@indeepsidhu.com

Documents: [Guide](docs/EmbrinOS_Guide.pdf) · [SDK](docs/EmbrinOS_SDK.pdf) · [Specification](docs/KyronOS_SRS.pdf) · [Pod structure](docs/POD_STRUCTURE.md) · [Branding](docs/BRANDING.md)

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

## Start at power-up

`hardware/stm32h747-disco/flash-xip.ps1 -Build` builds the `xip` preset and writes EmbrinOS into the
first 1.75 MB of internal flash, `0x08000000`, where it runs in place (about 246 KB used), and points
the Cortex-M7 boot address there. It writes only if that area is blank or holds an earlier image of
its own. The board's factory firmware was erased on request; the whole 2 MB, the option bytes and
the QSPI flash are backed up in `KyronOS-board-backup/` beside the repository. The Cortex-M4 stays
halted (option BCM4 = 0). The older image that copies itself to RAM (`flash.ps1`, at `0x081C0000`)
stays as a fallback; do not use `flash.ps1 -Undo`, it points the boot address at blank flash. Loading
into RAM (`run-ram.ps1`, the `debug` preset) keeps working and writes nothing.

## Pods

Each Pod in `user/pods/<name>` has a 96x96 `icon.png`, its own place in QSPI flash, and its own stack
and heap sizes (`embrin_add_pod` in its `CMakeLists.txt`). Its code runs from flash; only the stack,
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
| 8 | `sound` (Sound Meter) | Loudness, waveform and frequency bars from the microphone |
| 9 | `chip` (Chip Monitor) | Processor temperature, supply and backup battery voltage |
| 10 | `controls` (Control Pad) | Joystick and button, with a reaction test |
| 11 | `photos` | Shows a picture stored with the app |
| 13 | `ports` | Shows seven port types (serial, CAN, SPI, I2C, analog, digital, PWM), tried once a second |
| 14 | `saver` | Counts taps and keeps them in a file |
| 16 | `skyglide` | Hold to climb through four painted worlds (10 MB) |
| 112 | `movie` (Movies) | Plays `.avi` (motion JPEG) and `.emv` films from SD or USB, with sound |

Pods share 101 MB of flash in 128 KB blocks; one Pod can be up to 96 MB, and the Menu fits a new one
in wherever there is room, moving others only if it must. The Menu also shows the free room. `hello`, `badread`, `spin` and
`overflow` are test Pods and are not installed by default.

`horizons` is a large Pod (9.2 MB): a gallery of twelve artworks that `make_art.py` paints when
it is built (needs numpy and Pillow). Build it in `user/pods/horizons`, copy `user/kpod/horizons.kpod` to
an SD card or USB drive and install it from the Menu.

`skyglide` is a large game (10.3 MB): hold to climb through four painted worlds. It and
`horizons` cannot both be installed; each takes most of the Pod flash.

Pods read sensors with `kg_sensor` (KGate 0.4). A sensor driver starts when a Pod first asks and is
shut down when the Pod ends. There are no permissions yet, so any Pod can use the microphone.

The apps draw with `user/sdk/gfx/pg.h` (gradients, smooth shapes, own line font): a Pod draws a whole
frame in its own RAM and hands it to the kernel with one `kg_blit` call.

## Movies and sound

The Movies Pod plays motion JPEG `.avi` files as they are (PCM sound, 48 kHz, up to 30 pictures a
second, 800x480 at most, 2 GB at most) and `.emv` files made by `python tools/movie.py video.mp4`
(needs ffmpeg). Tap the left or right side of the picture to go back or on ten seconds, the middle
to pause; paused, the bar jumps to any place and **Full** hides the system bar (hold the top right
corner for two seconds to leave). Sound is SAI1 and the WM8994 codec (`audio = on` in `embrin.cfg`);
pictures are decoded by the chip's JPEG unit. KGate 0.7 and 0.8; see the SDK, section 12.

## Look

At start-up the EmbrinOS logo is shown. Home shows eight icons a page; swipe sideways to change page (dots show which). Lettering is Inter
(SIL OFL, `third_party/Inter`), close to the iPhone's own font; regenerate it with
`python tools/make-fonts.py Inter.ttf`. Icons come from `tools/make-icons.py`. Pods use the flat
palette in `user/sdk/gfx/pg.h`.

## State

| Working | Not built yet |
|---|---|
| Kernel on FreeRTOS, MPU sandbox, watchdog | Running two Pods at once |
| SDRAM, 800x480 display, touch | Settings Pod |
| Pods stored in and executed from QSPI flash; Pod files on LittleFS | Settings and Pods kept as files |
| Movies and sound from SD or USB, full screen | Sound input from the jack |
| Home screen, Menu install and uninstall | Permissions |
| `embrin.cfg`, header-pin drivers, signed Pods | WebAssembly (WAMR) Pods |
| | KyBoot, updates, ESP32-S3 port |

## Layout

`kernel/` (with `services/` and `include/embrin/` inside it) holds no hardware code. `hardware/stm32h747-disco/` holds the
drivers. `user/` holds the apps (`pods/`), the SDK (`sdk/`) and built files (`kpod/`). `tools/` and `tests/` run on the PC.

## embrin.cfg and the header pins

`hardware/stm32h747-disco/embrin.cfg` switches drivers on and off; `write-config.ps1` writes it to the
board (two checksummed copies), and it applies at the next start. A driver that is off takes no RAM
or pins. All header pins are 3.3 V.

| Driver | Pins | Needs |
|---|---|---|
| `uart8` serial | D1 transmit, D0 receive | a MAX3232-type converter for RS232 |
| `i2c4` | D15 SCL, D14 SDA | shared with the touch screen; the board's own chips are blocked |
| `spi5` | D13, D11, D12, D10 (select) | |
| `can1` | STMod+ 19 (TX), 20 (RX) | a CAN transceiver |
| `pwm` | D3, D5, D9 | |
| `adc` | A0 | 0 to 3.3 V |
| `gpio` | D2, D4, D7, D8 | |

Also switchable: `mic`, `chip`, `controls`, `sdcard`, `usb`. Apps reach the buses with `kg_serial_*`,
`kg_i2c`, `kg_spi`, `kg_can_*`, `kg_pwm`, `kg_adc_mv` and `kg_gpio_*` (KGate 0.5); the Ports app
tries each one. Serial and CAN have been tested by loopback only; I2C, SPI, PWM and digital pins have
not been tested against external parts. Ethernet (`ethernet = on`, DHCP, DNS, TCP and an SNTP clock in lwIP; excludes `mic`, both use PC1; on this board the PHY is only readable after solder-bridge changes, see the SDK) gets an address on a real network, and apps get TCP sockets, name lookup, an internet clock and random numbers (KGate 0.10). The Azure app uses them with mbedTLS (kept inside the app) to send readings to an Azure IoT Hub and show messages back; setup is in `tools/azure-certs.py` and `tools/azure-watch.py`. Not yet built: UDP and listening sockets, USB device, USB serial
adapters, the [pins] section, and the other options of SRS Appendix A.

## Signed apps

The Menu installs a `.kpod` file only if it carries your signature (ECDSA P-256). Run
`python tools/kpod-sign.py keygen` once (needs the Python package `cryptography`): it keeps the
private key in `~/.embrinos/signing-key.pem`, outside the project, and writes the public key into
the kernel. Every Pod build then signs its file. Back the private key up, and never commit it.
To sign an existing file: `python tools/kpod-sign.py sign app.kpod`. `install-pod.ps1`, which
writes through the debugger, does not check signatures.

## From a HEX file

`tools/hex2kpod.py app.hex --elf app.elf` turns the Intel HEX file of a Pod (built with the SDK, so it
starts with the Pod header) into a signed `.kpod`. Without `--elf` the app installs only at the flash
address it was linked for. `tools/build-exe.ps1` makes `tools/bin/hex2kpod.exe`, which needs no
Python; it takes the same arguments and uses your private key from the same place.

## Installing and removing apps on the board

Tap **Menu** at the top right of Home. Uninstall removes an app. Install opens a FAT32 SD card, or a FAT32 USB drive on the micro-AB connector CN1 (with an OTG adapter), and installs a `.kpod` file from any folder, after checking it. The USB code is ST's USB Host library (`hardware/stm32h747-disco/vendor/usbh`, licence SLA0044).
