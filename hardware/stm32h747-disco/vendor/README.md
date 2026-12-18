# Vendor files

Files from STM32CubeH7 1.11.2 (STMicroelectronics), unmodified except the two `*_conf.h` files made from ST templates, copied so the port builds
without a local Cube package. Only the files this port needs are included.
Licences: see the LICENSE.txt in `cmsis/`, `cmsis/device/` and `hal/`.
`startup/` files come from `cmsis/device` and share its licence.

`bsp/Components/wm8994/` is the audio codec driver from github.com/STMicroelectronics/stm32-wm8994
(BSD-3, see its LICENSE.md), unmodified.

`ethernet/lan8742/` is the Ethernet PHY driver from github.com/STMicroelectronics/stm32-lan8742 (BSD-3), unmodified;
`hal/` also holds the ETH driver from github.com/STMicroelectronics/stm32h7xx-hal-driver. The network stack is lwIP 2.2.0
(BSD-3) in `third_party/lwip`, with its settings in `src/lwipopts.h`. One function, `sys_timeouts_reset`,
was added to `third_party/lwip/src/core/timeouts.c`; the rest is unmodified.

`bsp/` is ST's board support for SDRAM, display, touch and their chips; licences are in its folders
and file headers.
