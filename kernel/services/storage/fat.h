/* Read-only FAT16 and FAT32, enough to find and load files on a card or drive.
 * Names are shown in ASCII. Plain C, tested on the PC. */
#ifndef EMBRIN_FAT_H
#define EMBRIN_FAT_H

#include <stdbool.h>
#include <stdint.h>

#define FAT_SECTOR 512U
#define FAT_NAME_MAX 64

typedef bool (*fat_read_fn)(void *ctx, uint32_t sector, uint8_t *buffer);

typedef struct {
    fat_read_fn read;
    void *ctx;
    bool fat32;
    uint32_t fat_start, data_start, root_start, root_sectors;
    uint32_t cluster_sectors, clusters, root_cluster;
    uint32_t cached; /* sector held in "sector" */
    uint8_t sector[FAT_SECTOR];
} fat_t;

typedef struct {
    char name[FAT_NAME_MAX];
    uint32_t cluster, size;
    bool is_dir;
} fat_entry_t;

/* Cluster number that stands for the top folder. */
#define FAT_ROOT 0U

/* Reads the volume (first partition, or an unpartitioned card); false if not FAT16/32. */
bool fat_mount(fat_t *fat, fat_read_fn read, void *ctx);
/* Fills "entry" with item number "index" of the folder; false past the last one. */
bool fat_entry(fat_t *fat, uint32_t dir, uint32_t index, fat_entry_t *entry);
/* Loads a whole file into "buffer"; false if it is larger than "room" or cannot be read. */
bool fat_load(fat_t *fat, const fat_entry_t *file, uint8_t *buffer, uint32_t room);

#endif
