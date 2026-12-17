/* Where native Pods run on this board: SDRAM (32 MB at 0xD0000000).
 * The first 4 MB are kept for framebuffers. Aligned to its size for the MPU (POD-06). */
MEMORY
{
    POD (rwx) : ORIGIN = 0xD0400000, LENGTH = 4M
}
