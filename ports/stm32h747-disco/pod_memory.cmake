# Where native Pods live on this board. Must match src/memmap.h.
set(KYRON_POD_STORE 0x97000000)      # QSPI flash, memory mapped; code executes from here
set(KYRON_POD_PLACE_SIZE 0x00020000) # 128 KB per Pod, aligned for the MPU
set(KYRON_POD_PLACES 16)
set(KYRON_POD_RAM 0xD0400000)        # SDRAM; one Pod runs at a time
set(KYRON_POD_RAM_SIZE 0x00400000)
