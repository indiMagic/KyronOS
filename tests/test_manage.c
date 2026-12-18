/* Host test: the Menu screen with a FAT16 card, install, checks and uninstall.
 * gcc -std=c11 -Ikernel/include -Ikernel -Ikernel/services/graphics -Ikernel/services/storage -Ikernel/services/manage -Ikernel/services/sign
 *     tests/test_manage.c kernel/services/manage/manage.c kernel/services/storage/fat.c kernel/pod_image.c
 *     kernel/services/graphics/graphics.c kernel/services/graphics/font/inter.c -o test && ./test */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "fat.h"
#include "embrin/kgate.h"
#include "embrin/pod.h"
#include "embrin/port.h"
#include "manage.h"
#include "sign.h"

#define PLACE 0x8000U
#define PLACES 4U
#define SECTORS 4400U
#define FAT_AT 1U
#define ROOT_AT 19U  /* one reserved sector and one FAT of 18 */
#define DATA_AT 51U  /* 32 sectors of top folder */

static uint8_t disk[SECTORS * FAT_SECTOR];
static uint8_t store[PLACES][PLACE];
static uint8_t stage[PLACE * 8];
static uint16_t memory[800 * 480];
static int written = -1, erased = -1;

/* The real check is tested in test_sign.c. */
static const char *bad_signature;
const char *kpod_verify(const uint8_t *file, uint32_t file_size, uint32_t *signed_size)
{
    (void)file;
    *signed_size = file_size;
    return bad_signature;
}

/* ---- fake port ---- */
uint16_t *port_display_buffer(uint16_t *w, uint16_t *h) { *w = 800; *h = 480; return memory; }
void port_display_present(void) {}
void port_display_present_rows(uint16_t y, uint16_t rows) { (void)y; (void)rows; }
static char room_line[96]; /* the last report of free space */
void port_log(const char *line)
{
    if (strstr(line, "free for apps") != NULL) {
        snprintf(room_line, sizeof room_line, "%s", line);
    }
}
uint32_t port_pod_store_count(void) { return PLACES; }
uint8_t *port_pod_store(uint32_t i, uint32_t *size) { *size = (PLACES - i) * PLACE; return store[i]; }
void port_pod_memory(uint8_t **base, uint32_t *size) { *base = (uint8_t *)0x24040000; *size = 0x40000; }
void port_pod_frame(uint8_t **base, uint32_t *size) { *base = stage; *size = sizeof stage; }
void port_staging(uint8_t **base, uint32_t *size) { *base = stage; *size = sizeof stage; }
uint16_t port_pod_arch(void) { return KPOD_ARCH_ARMV7EM; }
bool port_pod_store_erase(uint32_t i)
{
    kpod_header_t h;
    memcpy(&h, store[i], sizeof h);
    const uint32_t size = h.magic == KPOD_MAGIC ? kpod_stored_size(store[i], (PLACES - i) * PLACE) : 1U;
    erased = (int)i;
    memset(store[i], 0xFF, kpod_span(size, PLACE));
    return true;
}
bool port_pod_store_write(uint32_t i, const uint8_t *image, uint32_t size)
{
    written = (int)i;
    memcpy(store[i], image, size);
    return true;
}
static uint32_t blocks_erased;
uint32_t port_flash_blocks(void) { return 20; }
bool port_flash_erase_block(uint32_t i) { assert(i == blocks_erased); blocks_erased++; return true; }
uint32_t port_media_count(void) { return 2; }
const char *port_media_name(uint32_t m) { return m == 0 ? "SD card" : "USB drive"; }
void port_media_close(uint32_t m) { (void)m; }
const char *port_media_open(uint32_t m) { return m == 0 ? NULL : "not supported"; }
bool port_media_read(uint32_t m, uint32_t s, uint8_t *buffer)
{
    if (m != 0 || s >= SECTORS) {
        return false;
    }
    memcpy(buffer, disk + s * FAT_SECTOR, FAT_SECTOR);
    return true;
}

static bool card_read(void *ctx, uint32_t s, uint8_t *buf)
{
    (void)ctx;
    return port_media_read(0, s, buf);
}

/* ---- a card built by hand ---- */
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static void chain(uint32_t cluster, uint32_t next) { put16(disk + FAT_AT * FAT_SECTOR + cluster * 2, next); }
static uint8_t *cluster_at(uint32_t c) { return disk + (DATA_AT + c - 2) * FAT_SECTOR; }

static void entry(uint8_t *at, const char *short_name, uint8_t attr, uint32_t cluster, uint32_t size)
{
    memcpy(at, short_name, 11);
    at[11] = attr;
    put16(at + 26, cluster);
    put32(at + 28, size);
}

static void long_entry(uint8_t *at, const char *name)
{
    static const uint8_t place[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    at[0] = 0x41;
    at[11] = 0x0F;
    for (size_t i = 0; i < 13; i++) {
        put16(at + place[i], i < strlen(name) ? (uint8_t)name[i] : i == strlen(name) ? 0 : 0xFFFF);
    }
}

static uint32_t crc(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFU;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; i++) {
            c = (c >> 1) ^ (0xEDB88320U & (0U - (c & 1U)));
        }
    }
    return ~c;
}

#define IMAGE (80U + KPOD_ICON_BYTES + 16U) /* many clusters */

static void make_pod(uint8_t *out, uint32_t place, const char *name)
{
    kpod_header_t h = {KPOD_MAGIC, KPOD_HEADER_VERSION, KPOD_ARCH_ARMV7EM, KG_API_MAJOR,
                       KG_API_MINOR, (uint32_t)(uintptr_t)store[place], 0, 80, 0x24040000, 4096,
                       1024, 1024, 0, 0, ""};
    h.image_size = IMAGE;
    h.entry = (h.flash_addr + 100) | 1U;
    snprintf(h.name, sizeof h.name, "%s", name);
    memset(out, 0, IMAGE);
    memcpy(out, &h, sizeof h);
    h.crc32 = crc(out, h.image_size);
    memcpy(out, &h, sizeof h);
}

/* The address table of a test Pod: only its entry point has to follow it. */
static void add_table(uint8_t *image, uint32_t size)
{
    const uint32_t offsets[1] = {offsetof(kpod_header_t, entry)};
    const uint32_t head[3] = {KPOD_RELOC_MAGIC, 1, crc((const uint8_t *)offsets, sizeof offsets)};
    memcpy(image + size, head, sizeof head);
    memcpy(image + size + sizeof head, offsets, sizeof offsets);
}

#define BIG 40000U /* two blocks */

/* Whether a Pod of this name is whole and in its right place; its block, or -1. */
static int find(const char *name)
{
    for (uint32_t i = 0; i < PLACES; i++) {
        kpod_header_t h;
        memcpy(&h, store[i], sizeof h);
        if (h.magic == KPOD_MAGIC && strcmp(h.name, name) == 0) {
            assert(h.flash_addr == (uint32_t)(uintptr_t)store[i]);
            assert(h.entry == ((h.flash_addr + 100) | 1U));
            return (int)i;
        }
    }
    return -1;
}

/* Installs Last.kpod, the file at the end of the dragged list. */
static void install_last(void)
{
    manage_open();
    assert(manage_tap(400, 70));  /* Install */
    assert(manage_tap(400, 70));  /* SD card */
    assert(manage_tap(400, 70));  /* apps */
    for (int i = 0; i < 40; i++) {
        manage_touch(false, 400, 60);
    }
    manage_touch(true, 400, 400);
    manage_touch(true, 400, 60);
    for (int i = 0; i < 100; i++) {
        manage_touch(false, 400, 60);
        manage_draw();
    }
    manage_touch(true, 400, 440);
    manage_touch(false, 400, 440);
    assert(manage_tap(550, 430)); /* Install, or nothing on a message */
}

int main(void)
{
    uint8_t *b = disk;
    put16(b + 11, FAT_SECTOR);
    b[13] = 1;
    put16(b + 14, 1);
    b[16] = 1;
    put16(b + 17, 512);
    put16(b + 19, SECTORS);
    put16(b + 22, 18);
    put16(b + 510, 0xAA55);

    uint8_t *root = disk + ROOT_AT * FAT_SECTOR;
    entry(root, "CARD LABEL ", 0x08, 0, 0);
    entry(root + 32, "APPS       ", 0x10, 2, 0);
    chain(2, 0xFFFF);
    long_entry(cluster_at(2), "Game.kpod");
    entry(cluster_at(2) + 32, "GAME~1  KPO", 0x20, 3, IMAGE);
    entry(cluster_at(2) + 64, "NOTES   TXT", 0x20, 60, 10);
    const uint32_t last = 3 + (IMAGE + FAT_SECTOR - 1) / FAT_SECTOR - 1;
    for (uint32_t c = 3; c <= last; c++) {
        chain(c, c == last ? 0xFFFF : c + 1);
    }

    static fat_t fat;
    fat_entry_t e;
    assert(port_media_open(0) == NULL);
    memset(store, 0xFF, sizeof store);
    make_pod(cluster_at(3), 1, "Game");

    /* The reader: long names, folders and a file across clusters. */
    assert(fat_mount(&fat, card_read, NULL));
    assert(fat_entry(&fat, FAT_ROOT, 0, &e) && e.is_dir && strcmp(e.name, "apps") == 0);
    assert(!fat_entry(&fat, FAT_ROOT, 1, &e));
    assert(fat_entry(&fat, 2, 0, &e) && strcmp(e.name, "Game.kpod") == 0 && e.size == IMAGE);
    static uint8_t out[IMAGE];
    assert(fat_load(&fat, &e, out, sizeof out) && memcmp(out, cluster_at(3), IMAGE) == 0);
    assert(!fat_load(&fat, &e, out, IMAGE - 1));
    e.size = IMAGE + 4096; /* longer than its chain */
    static uint8_t big[IMAGE + 4096];
    assert(!fat_load(&fat, &e, big, sizeof big));

    /* Uninstall through the screen: Uninstall, first app, Remove. */
    make_pod(store[2], 2, "Old app");
    manage_open();
    /* Four blocks of 32 KB, one taken: the other three are free, two of them together. */
    assert(strcmp(room_line, "Menu: 96 KB free for apps, largest that fits 64 KB") == 0);
    manage_draw();
    assert(manage_tap(400, 130));
    assert(manage_tap(400, 70));
    assert(manage_tap(550, 430));
    assert(erased == 2);
    assert(manage_tap(400, 430)); /* OK */
    assert(manage_tap(40, 20));   /* back to the menu */

    /* A damaged file is refused and nothing is written. */
    cluster_at(3)[200] ^= 1;
    assert(manage_tap(400, 70));  /* Install */
    assert(manage_tap(400, 70));  /* SD card */
    assert(manage_tap(400, 70));  /* apps */
    assert(manage_tap(400, 70));  /* Game.kpod */
    assert(manage_tap(400, 430)); /* OK on the reason */
    assert(written == -1);

    cluster_at(3)[200] ^= 1;

    /* A file with a wrong signature is refused, however good its contents. */
    bad_signature = "signature does not match";
    assert(manage_tap(400, 70));  /* Game.kpod */
    assert(manage_tap(400, 430)); /* OK on the reason */
    assert(written == -1);
    bad_signature = NULL;

    /* The same file, intact, is installed in the place it was built for. */
    assert(manage_tap(400, 70));  /* Game.kpod */
    manage_draw();
    assert(written == -1);
    assert(manage_tap(550, 430)); /* Install */
    assert(written == 1 && memcmp(store[1], cluster_at(3), IMAGE) == 0);
    manage_tap(400, 430);

    /* Linked for a place another app holds: it is moved to a free one. */
    make_pod(cluster_at(3), 1, "Other");
    const uint32_t offsets[1] = {offsetof(kpod_header_t, entry)};
    const uint32_t head[3] = {KPOD_RELOC_MAGIC, 1, crc((const uint8_t *)offsets, sizeof offsets)};
    memcpy(cluster_at(3) + IMAGE, head, sizeof head);
    memcpy(cluster_at(3) + IMAGE + sizeof head, offsets, sizeof offsets);
    put32(cluster_at(2) + 32 + 28, IMAGE + 16);
    assert(manage_tap(400, 70));  /* Install */
    assert(manage_tap(400, 70));  /* SD card */
    assert(manage_tap(400, 70));  /* apps */
    assert(manage_tap(400, 70));  /* Game.kpod */
    assert(manage_tap(550, 430)); /* Install */
    kpod_header_t moved;
    memcpy(&moved, store[0], sizeof moved);
    assert(written == 0 && moved.flash_addr == (uint32_t)(uintptr_t)store[0]);
    assert(moved.entry == ((moved.flash_addr + 100) | 1U));
    manage_tap(400, 430);
    assert(!manage_tap(40, 20)); /* the message led to the menu; Close */

    /* A list longer than the screen is dragged to reach its end. */
    for (int i = 0; i < 11; i++) { /* folders, to push the last file off the screen */
        char short_name[12];
        snprintf(short_name, sizeof short_name, "DIR%02d      ", i);
        entry(cluster_at(2) + 96 + 32 * i, short_name, 0x10, 2, 0);
    }
    long_entry(cluster_at(2) + 448, "Last.kpod");
    entry(cluster_at(2) + 480, "LAST~1  KPO", 0x20, 3, IMAGE + 16);
    memset(store, 0xFF, sizeof store);
    make_pod(cluster_at(3), 1, "Last");
    memcpy(cluster_at(3) + IMAGE, head, sizeof head);
    memcpy(cluster_at(3) + IMAGE + sizeof head, offsets, sizeof offsets);
    written = -1;
    manage_open();
    manage_touch(true, 760, 20); /* the finger that opened the Menu does nothing */
    manage_touch(false, 760, 20);
    assert(manage_tap(400, 70));  /* Install */
    assert(manage_tap(400, 70));  /* SD card */
    assert(manage_tap(400, 70));  /* apps */
    manage_touch(true, 400, 400); /* drag up, from a row, which must not open it */
    manage_touch(true, 400, 60);
    for (int i = 0; i < 100; i++) {
        manage_touch(false, 400, 60);
        manage_draw();
    }
    manage_touch(true, 400, 440); /* the last row, now at the bottom */
    manage_touch(false, 400, 440);
    assert(manage_tap(550, 430)); /* Install */
    assert(written >= 0 && strcmp((const char *)store[written] + offsetof(kpod_header_t, name), "Last") == 0);
    /* Two free blocks that are apart: an app is moved so that a two-block one fits. */
    static uint8_t file[BIG + 16];
    make_pod(file, 0, "Big");
    kpod_header_t h;
    memcpy(&h, file, sizeof h);
    h.image_size = BIG;
    h.crc32 = 0;
    memcpy(file, &h, sizeof h);
    h.crc32 = crc(file, BIG);
    memcpy(file, &h, sizeof h);
    add_table(file, BIG);
    memcpy(cluster_at(3), file, sizeof file);
    put32(cluster_at(2) + 480 + 28, sizeof file);
    for (uint32_t c = 3; c < 3 + (sizeof file + FAT_SECTOR - 1) / FAT_SECTOR; c++) {
        chain(c, c + 1);
    }
    chain(3 + (sizeof file + FAT_SECTOR - 1) / FAT_SECTOR - 1, 0xFFFF);

    memset(store, 0xFF, sizeof store);
    make_pod(store[1], 1, "One"); /* without a table it stays where it is */
    make_pod(store[3], 3, "Three");
    written = -1;
    install_last();
    assert(written == -1 && find("Big") == -1 && find("One") == 1 && find("Three") == 3);

    memset(store, 0xFF, sizeof store);
    make_pod(store[1], 1, "One");
    add_table(store[1], IMAGE);
    make_pod(store[3], 3, "Three");
    add_table(store[3], IMAGE);
    install_last();
    const int big_at = find("Big"), one = find("One"), three = find("Three");
    assert(big_at >= 0 && one >= 0 && three >= 0);
    assert(one != big_at && one != big_at + 1 && three != big_at && three != big_at + 1);
    assert((one != 1) + (three != 3) == 1); /* only one of them had to move */

    /* Erase all asks twice, and tapping the same spot again does not confirm. */
    manage_open();
    assert(manage_tap(400, 190)); /* Erase all */
    assert(manage_tap(550, 430)); /* Continue */
    assert(manage_tap(550, 430)); /* the same spot is now Cancel */
    assert(blocks_erased == 0);
    assert(manage_tap(400, 190));
    assert(manage_tap(250, 430)); /* Cancel */
    assert(blocks_erased == 0);
    assert(manage_tap(400, 190));
    assert(manage_tap(550, 430)); /* Continue */
    assert(manage_tap(250, 430)); /* Erase all */
    assert(blocks_erased == 20);
    manage_tap(400, 430);
    puts("manage: all tests passed");
    return 0;
}
