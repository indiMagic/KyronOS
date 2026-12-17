# Where native Pods live on this board. Must match src/memmap.h.
set(KYRON_POD_STORE 0x97000000)      # QSPI flash, memory mapped; code executes from here
set(KYRON_POD_PLACE_SIZE 0x00020000) # 128 KB blocks; a Pod takes as many as it needs
set(KYRON_POD_PLACES 126)            # 15.75 MB; the last 256 KB of the flash is not ours
set(KYRON_POD_MAX_SIZE 0x00E00000)   # 14 MB, the largest one Pod the MPU can fence here
set(KYRON_POD_RAM 0x24040000)        # internal AXI SRAM; one Pod runs at a time
set(KYRON_POD_RAM_SIZE 0x00040000)
set(KYRON_POD_FRAME 0xD0400000)      # SDRAM, for the Pod's drawing frame
set(KYRON_POD_FRAME_SIZE 0x00100000)
