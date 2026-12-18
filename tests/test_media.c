/* Host test: finding movies on a FAT16 card and reading one in pieces of every size.
 * gcc -std=c11 -Ikernel/include -Ikernel/services/storage -Ikernel/services/media
 *     tests/test_media.c kernel/services/media/media.c kernel/services/storage/fat.c -o test && ./test */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "embrin/kgate.h"
#include "embrin/port.h"
#include "fat.h"
#include "media.h"

#define SECTORS 9000U
#define FAT_AT 1U
#define ROOT_AT 37U  /* one reserved sector and one FAT of 36 */
#define DATA_AT 69U  /* 32 sectors of top folder */
#define CLUSTER 2U   /* sectors */
#define SIZE 20000U

static uint8_t disk[SECTORS * FAT_SECTOR];
static uint32_t many; /* reads of several sectors */

uint32_t port_media_count(void) { return 2; }
const char *port_media_open(uint32_t m) { return m == 0 ? NULL : "No USB drive connected"; }
void port_media_close(uint32_t m) { (void)m; }
void port_log(const char *line) { (void)line; }
bool port_media_read(uint32_t m, uint32_t s, uint8_t *b)
{
    (void)m;
    assert(s < SECTORS);
    memcpy(b, disk + s * FAT_SECTOR, FAT_SECTOR);
    return true;
}
bool port_media_read_many(uint32_t m, uint32_t s, uint8_t *b, uint32_t n)
{
    (void)m;
    assert(n > 0 && s + n <= SECTORS);
    memcpy(b, disk + s * FAT_SECTOR, n * FAT_SECTOR);
    many++;
    return true;
}

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void chain(uint32_t c, uint32_t next) { put16(disk + FAT_AT * FAT_SECTOR + c * 2, next); }
static uint8_t *cluster(uint32_t c) { return disk + (DATA_AT + (c - 2) * CLUSTER) * FAT_SECTOR; }
static void entry(uint8_t *p, const char *name, uint8_t attr, uint32_t first, uint32_t size)
{
    memcpy(p, name, 11);
    p[11] = attr;
    put16(p + 26, first);
    put16(p + 28, size);
    put16(p + 30, size >> 16);
}

int main(void)
{
    uint8_t *b = disk;
    put16(b + 11, FAT_SECTOR);
    b[13] = CLUSTER;
    put16(b + 14, 1);
    b[16] = 1;
    put16(b + 17, 512);
    put16(b + 19, SECTORS);
    put16(b + 22, 36);
    put16(b + 510, 0xAA55);

    uint8_t *root = disk + ROOT_AT * FAT_SECTOR;
    entry(root, "ONE     EMV", 0x20, 0, 0);
    entry(root + 32, "NOTES   TXT", 0x20, 0, 0);
    entry(root + 96, "CLIP    AVI", 0x20, 0, 0);
    entry(root + 64, "MOVIES     ", 0x10, 2, 0);
    chain(2, 0xFFFF);
    entry(cluster(2), "FILM    EMV", 0x20, 10, SIZE);

    /* A file in clusters that are not next to each other. */
    static uint8_t contents[SIZE];
    const uint32_t clusters = (SIZE + CLUSTER * FAT_SECTOR - 1) / (CLUSTER * FAT_SECTOR);
    for (uint32_t i = 0; i < SIZE; i++) {
        contents[i] = (uint8_t)(i * 7 + i / 251);
    }
    for (uint32_t i = 0; i < clusters; i++) {
        const uint32_t c = 10 + i * 3, n = CLUSTER * FAT_SECTOR;
        chain(c, i + 1 == clusters ? 0xFFFF : c + 3);
        memcpy(cluster(c), contents + i * n, SIZE - i * n < n ? SIZE - i * n : n);
    }

    static uint8_t out[SIZE + 8];
    assert(media_play(0) == KG_ERR_MEDIA);
    assert(media_open(7) == KG_ERR_MEDIA);
    assert(media_open(1) == KG_ERR_ABSENT);
    assert(media_open(0) == 3);
    assert(strcmp(media_name(0), "one.emv") == 0 && strcmp(media_name(1), "clip.avi") == 0);
    assert(strcmp(media_name(2), "film.emv") == 0);
    assert(media_name(3) == NULL && media_play(3) == KG_ERR_MEDIA);

    static const uint32_t pieces[] = {1, 8, 511, 512, 513, 1024, 3000, SIZE};
    for (unsigned p = 0; p < sizeof pieces / sizeof pieces[0]; p++) {
        assert(media_play(2) == (int32_t)SIZE);
        memset(out, 0, sizeof out);
        uint32_t done = 0;
        for (int32_t n; (n = media_read(out + done, pieces[p])) != 0; done += (uint32_t)n) {
            assert(n > 0);
        }
        assert(done == SIZE && memcmp(out, contents, SIZE) == 0);
    }
    assert(many > 0);
    assert(media_seek(17) == 0 && media_read(out, 5000) == 5000 && memcmp(out, contents + 17, 5000) == 0);
    assert(media_seek(3) == 0 && media_read(out, 100) == 100 && memcmp(out, contents + 3, 100) == 0);
    assert(media_seek(SIZE) == 0 && media_read(out, 1) == 0 && media_seek(SIZE + 1) == KG_ERR_MEDIA);

    /* A chain cut short is reported, not read past. */
    chain(13, 0xFFFF);
    assert(media_play(2) == (int32_t)SIZE && media_read(out, SIZE) == KG_ERR_MEDIA);
    media_close();
    assert(media_read(out, 1) == KG_ERR_MEDIA);
    puts("media: all tests passed");
    return 0;
}
