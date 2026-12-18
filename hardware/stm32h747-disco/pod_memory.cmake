# Where native Pods live on this board. Must match src/memmap.h.
set(EMBRIN_POD_STORE 0x90000000)      # QSPI flash, memory mapped; code executes from here
set(EMBRIN_POD_PLACE_SIZE 0x00020000) # 128 KB blocks; a Pod takes as many as it needs
set(EMBRIN_POD_PLACES 808)            # 101 MB; then 26 MB of storage and 1 MB of settings
set(EMBRIN_POD_MAX_SIZE 0x06000000)   # 96 MB, the largest one Pod the MPU can fence here
set(EMBRIN_POD_RAM 0x24040000)        # internal AXI SRAM; one Pod runs at a time
set(EMBRIN_POD_RAM_SIZE 0x00040000)
set(EMBRIN_POD_FRAME 0xD0400000)      # SDRAM, for the Pod's drawing frame
set(EMBRIN_POD_FRAME_SIZE 0x00100000)
