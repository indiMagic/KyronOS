/* A file is loaded into memory and checked completely before the flash is touched. A Pod takes
 * as many flash blocks as it needs and is moved (relocated) to where there is room. */
#include "manage.h"

#include <stdio.h>
#include <string.h>

#include "fat.h"
#include "graphics.h"
#include "embrin/pod.h"
#include "embrin/port.h"
#include "pod_image.h"
#include "sign.h"

#define BAR_H 48
#define ROW_TOP 58
#define ROW_H 56
#define DRAG_MIN 12 /* a finger that moves further than this scrolls instead of tapping */
#define BUTTON_Y 410
#define BUTTON_H 56
#define DEPTH 8
#define NONE 0xFFFFFFFFU
#define MAX_BLOCKS 256U /* flash blocks of the Pod area */
#define MAX_ITEMS 500U /* items of one folder that are looked at */
#define MAX_PLACES 64U /* Pods listed for removal */
#define MAX_SHOWN 128 /* folders and files listed in one folder */

#define PAPER GFX_RGB(236, 236, 240)
#define CARD  GFX_RGB(255, 255, 255)
#define INK   GFX_RGB(24, 24, 24)
#define GREY  GFX_RGB(110, 110, 116)
#define WHITE GFX_RGB(255, 255, 255)
#define BLUE  GFX_RGB(10, 132, 255)
#define RED   GFX_RGB(215, 50, 40)

typedef enum { MENU, REMOVE_LIST, REMOVE_ASK, SOURCES, BROWSE, INSTALL_ASK, MESSAGE } screen_t;

static screen_t screen, after; /* "after" follows a message */
static bool dirty;
/* How far each list is scrolled, in pixels. */
static int remove_scroll, browse_scroll;
/* The finger on a list: where it went down, whether it has moved, and the speed it left. */
static struct {
    bool down, tracking, dragged;
    int x, y, last, speed;
} finger;

static uint32_t places[MAX_PLACES], place_count;
static bool free_block[MAX_BLOCKS];       /* blank and not kept by any Pod */
static uint32_t free_bytes, largest_free; /* room left, and the largest app that fits */
static uint32_t chosen; /* first block to erase or write */
static uint32_t previous; /* block of an older copy to remove after installing, or NONE */

static fat_t fat;
static uint32_t media;
static uint32_t folder[DEPTH];
static int depth;
static fat_entry_t shown[MAX_SHOWN];
static int shown_count;

static uint32_t image_size;
static char line1[96], line2[96];

/* ---- Pods in flash ---- */

/* The name of the Pod in a place, or false if it holds none. */
static bool pod_name(uint32_t index, char *name)
{
    uint32_t room;
    const uint8_t *image = port_pod_store(index, &room);
    kpod_header_t h;

    if (image == NULL) {
        return false;
    }
    memcpy(&h, image, sizeof h);
    if (h.magic != KPOD_MAGIC) {
        return false;
    }
    h.name[KPOD_NAME_LEN - 1] = '\0';
    memcpy(name, h.name, KPOD_NAME_LEN);
    return true;
}

static uint32_t block_size(void)
{
    uint32_t block = 0;
    (void)port_pod_store(port_pod_store_count() - 1U, &block);
    return block;
}

/* Blocks kept for the Pod starting at "index", or 0 if none starts there. */
static uint32_t pod_blocks(uint32_t index)
{
    uint32_t room;
    const uint8_t *image = port_pod_store(index, &room);
    kpod_header_t h;

    memcpy(&h, image, sizeof h);
    if (h.magic != KPOD_MAGIC) {
        return 0;
    }
    if (h.flash_addr != (uint32_t)(uintptr_t)image || h.image_size < sizeof h ||
        h.image_size > room) {
        return 1; /* damaged: it can still be removed */
    }
    return kpod_span(h.image_size, block_size()) / block_size();
}

static void find_pods(void)
{
    place_count = 0;
    for (uint32_t i = 0; i < port_pod_store_count() && place_count < MAX_PLACES;) {
        const uint32_t blocks = pod_blocks(i);
        if (blocks != 0) {
            places[place_count++] = i;
        }
        i += blocks != 0 ? blocks : 1U;
    }
}

/* ---- Free space ---- */

static bool blank(uint32_t index)
{
    uint32_t room;
    const uint32_t *word = (const uint32_t *)(const void *)port_pod_store(index, &room);

    for (uint32_t i = 0; i < block_size() / 4U; i++) {
        if (word[i] != 0xFFFFFFFFU) {
            return false;
        }
    }
    return true;
}

/* True if an image of this size may start at block "index": well placed, and on free blocks or
 * those of the Pod at "own", which it replaces. Needs find_room() first. */
static bool fits(uint32_t index, uint32_t size, uint32_t own)
{
    const uint32_t block = block_size(), count = port_pod_store_count();
    const uint32_t blocks = kpod_span(size, block) / block;
    const uint32_t own_blocks = own != NONE ? pod_blocks(own) : 0U;

    if (size > count * block || !kpod_placed_ok(index * block, size, block) ||
        index + blocks > count) {
        return false;
    }
    for (uint32_t i = index; i < index + blocks; i++) {
        const bool mine = own != NONE && i >= own && i < own + own_blocks;
        if (!mine && !free_block[i]) {
            return false;
        }
    }
    return true;
}

/* Maps the free blocks and works out how much room there is for more apps. */
static void find_room(void)
{
    const uint32_t block = block_size();
    const uint32_t count = port_pod_store_count() < MAX_BLOCKS ? port_pod_store_count() : MAX_BLOCKS;
    uint32_t free_count = 0;

    for (uint32_t i = 0; i < count;) {
        const uint32_t n = pod_blocks(i);
        if (n == 0) {
            free_block[i] = blank(i);
            free_count += free_block[i] ? 1U : 0U;
            i++;
            continue;
        }
        for (uint32_t end = i + n; i < end && i < count; i++) {
            free_block[i] = false;
        }
    }
    free_bytes = free_count * block;
    largest_free = 0;
    for (uint32_t blocks = free_count; blocks > 0 && largest_free == 0; blocks--) {
        for (uint32_t i = 0; i + blocks <= count && largest_free == 0; i++) {
            if (fits(i, blocks * block, NONE)) {
                largest_free = blocks * block;
            }
        }
    }
    char line[96];
    snprintf(line, sizeof line, "Menu: %lu KB free for apps, largest that fits %lu KB",
             (unsigned long)(free_bytes / 1024U), (unsigned long)(largest_free / 1024U));
    port_log(line);
}

/* "9.5 MB" or "640 KB". */
static void size_text(char *out, size_t room, uint32_t bytes)
{
    const uint32_t mb = 1024U * 1024U;
    if (bytes >= mb) {
        const uint32_t tenths = (uint32_t)((uint64_t)bytes * 10U / mb);
        snprintf(out, room, "%lu.%lu MB", (unsigned long)(tenths / 10U), (unsigned long)(tenths % 10U));
    } else {
        snprintf(out, room, "%lu KB", (unsigned long)(bytes / 1024U));
    }
}

/* The block of the installed Pod with this name, or NONE. */
static uint32_t installed_as(const char *wanted)
{
    char name[KPOD_NAME_LEN];

    find_pods();
    for (uint32_t i = 0; i < place_count; i++) {
        if (pod_name(places[i], name) && strcmp(name, wanted) == 0) {
            return places[i];
        }
    }
    return NONE;
}

/* ---- Files ---- */

static bool read_sector(void *ctx, uint32_t sector, uint8_t *buffer)
{
    (void)ctx;
    return port_media_read(media, sector, buffer);
}

static bool is_kpod(const char *name)
{
    const size_t n = strlen(name);
    if (n < 5 || name[n - 5] != '.') {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        if ((name[n - 4 + i] | 0x20) != "kpod"[i]) {
            return false;
        }
    }
    return true;
}

/* Reads the folders and .kpod files of the current folder. */
static void list_folder(void)
{
    fat_entry_t entry;

    shown_count = 0;
    for (uint32_t i = 0; i < MAX_ITEMS && shown_count < MAX_SHOWN &&
                         fat_entry(&fat, folder[depth], i, &entry); i++) {
        if (!entry.is_dir && !is_kpod(entry.name)) {
            continue;
        }
        shown[shown_count++] = entry;
    }
}

static void draw(void);

/* ---- Actions ---- */

static void show(screen_t next)
{
    screen = next;
    finger.speed = 0;
    dirty = true;
    if (next == MENU) {
        find_room();
    }
}

static void message(const char *first, const char *second, screen_t then)
{
    snprintf(line1, sizeof line1, "%s", first);
    snprintf(line2, sizeof line2, "%s", second);
    after = then;
    show(MESSAGE);
}

static void open_source(uint32_t index)
{
    media = index;
    const char *error = port_media_open(index);
    if (error != NULL) {
        message(port_media_name(index), error, SOURCES);
        return;
    }
    if (!fat_mount(&fat, read_sector, NULL)) {
        message(port_media_name(index), "Not readable: it must be formatted as FAT32", SOURCES);
        return;
    }
    depth = 0;
    folder[0] = FAT_ROOT;
    browse_scroll = 0;
    show(BROWSE);
    list_folder();
}

/* Loads the file, checks it, finds room and moves it there; nothing is written yet. */
static void open_file(const fat_entry_t *file)
{
    uint8_t *stage, *ram;
    uint32_t stage_size, ram_size, room = 0;
    kpod_header_t h;

    message("Reading...", file->name, BROWSE);
    draw();
    port_staging(&stage, &stage_size);
    if (file->size < sizeof h || !fat_load(&fat, file, stage, stage_size)) {
        message(file->name, "The file cannot be read", BROWSE);
        return;
    }
    memcpy(&h, stage, sizeof h);
    if (h.magic != KPOD_MAGIC) {
        message(file->name, "Not a Pod", BROWSE);
        return;
    }
    /* Nothing else about the file is trusted until the signature has been checked (POD-05). */
    uint32_t file_size = 0;
    const char *error = kpod_verify(stage, file->size, &file_size);
    if (error != NULL) {
        port_log("Menu: file refused, bad or missing signature");
        message(file->name, error, BROWSE);
        return;
    }
    port_pod_memory(&ram, &ram_size);
    const uint8_t *base = port_pod_store(0, &room);
    /* First as it was built: this checks the whole file. The checksum covers image_size
     * bytes, so the file must hold them all. */
    kpod_limits_t limits = {h.flash_addr, room, (uint32_t)(uintptr_t)ram, ram_size,
                            port_pod_arch(), 0, 0};
    error = h.image_size > file_size ? "the file is cut short" : kpod_check(stage, &limits);
    if (error != NULL) {
        message(file->name, error, BROWSE);
        return;
    }

    const uint32_t block = block_size(), count = port_pod_store_count();
    const uint32_t linked = (h.flash_addr - (uint32_t)(uintptr_t)base) / block;
    h.name[KPOD_NAME_LEN - 1] = '\0';
    previous = installed_as(h.name);
    find_room();
    uint32_t index = NONE;
    if (previous != NONE && fits(previous, h.image_size, previous)) {
        index = previous; /* replace the older copy where it is */
    } else if (linked < count && fits(linked, h.image_size, NONE)) {
        index = linked;
    } else {
        for (uint32_t i = 0; i < count && index == NONE; i++) {
            index = fits(i, h.image_size, NONE) ? i : NONE;
        }
    }
    if (index == NONE) {
        char amount[16], why[64];
        size_text(amount, sizeof amount, largest_free);
        snprintf(why, sizeof why, "Too big: the largest that fits now is %s", amount);
        message(file->name, why, BROWSE);
        return;
    }
    const uint8_t *target = port_pod_store(index, &room);
    if ((uint32_t)(uintptr_t)target != h.flash_addr) {
        error = kpod_relocate(stage, file_size, (uint32_t)(uintptr_t)target);
    }
    if (error == NULL) {
        limits = (kpod_limits_t){(uint32_t)(uintptr_t)target, room, (uint32_t)(uintptr_t)ram,
                                 ram_size, port_pod_arch(), block, index * block};
        error = kpod_check(stage, &limits);
    }
    if (error != NULL) {
        message(file->name, error, BROWSE);
        return;
    }
    chosen = index;
    image_size = h.image_size;
    snprintf(line1, sizeof line1, "Install %.31s?", h.name);
    snprintf(line2, sizeof line2, "%lu KB.%s", (unsigned long)(image_size + 1023) / 1024,
             previous != NONE ? " It replaces the installed one." : "");
    show(INSTALL_ASK);
}

static void install(void)
{
    uint8_t *stage;
    uint32_t stage_size;
    char name[KPOD_NAME_LEN] = "";

    message("Installing...", "Do not switch off.", MENU);
    draw();
    port_staging(&stage, &stage_size);
    const bool ok = port_pod_store_write(chosen, stage, image_size);
    if (ok && previous != NONE && previous != chosen) {
        (void)port_pod_store_erase(previous); /* the older copy, only once the new one is in */
    }
    (void)pod_name(chosen, name);
    port_log(ok ? "Menu: Pod installed" : "Menu: install failed");
    message(ok ? name : "Install failed", ok ? "Installed." : "The flash place was not written.", MENU);
}

static void remove_pod(void)
{
    char name[KPOD_NAME_LEN] = "";

    (void)pod_name(chosen, name);
    message("Removing...", "Do not switch off.", REMOVE_LIST);
    draw();
    const bool ok = port_pod_store_erase(chosen);
    port_log(ok ? "Menu: Pod removed" : "Menu: remove failed");
    message(ok ? name : "Remove failed", ok ? "Removed." : "The flash place was not erased.",
            REMOVE_LIST);
}

/* ---- Screens ---- */

static void text(int x, int y, const char *s, uint16_t color, int large)
{
    gfx_text(gfx_screen(), x, y, s, (int)strlen(s), color, large);
}

static void centred(int cx, int y, const char *s, uint16_t color, int large)
{
    text(cx - gfx_text_width(s, (int)strlen(s), large) / 2, y, s, color, large);
}

/* The part of the screen a list scrolls in. */
static gfx_rect_t list_area(void)
{
    const gfx_rect_t all = gfx_screen();
    return (gfx_rect_t){0, BAR_H, all.w, all.h - BAR_H};
}

static int *list_scroll(void)
{
    return screen == REMOVE_LIST ? &remove_scroll : &browse_scroll;
}

static int list_count(void)
{
    return screen == REMOVE_LIST ? (int)place_count : shown_count;
}

/* The furthest the list can move: the last row ends just above the bottom edge. */
static int list_end(void)
{
    const int end = ROW_TOP - BAR_H + list_count() * ROW_H + 8 - list_area().h;
    return end > 0 ? end : 0;
}

static void scroll_by(int pixels)
{
    int *scroll = list_scroll();
    int to = *scroll + pixels;

    if (to >= list_end() || to <= 0) {
        to = to <= 0 ? 0 : list_end();
        finger.speed = 0;
    }
    dirty = dirty || to != *scroll;
    *scroll = to;
}

static void row(int index, const char *label, const char *right, uint16_t right_color)
{
    const gfx_rect_t area = list_area();
    const bool list = screen == REMOVE_LIST || screen == BROWSE;
    const int y = ROW_TOP + index * ROW_H - (list ? *list_scroll() : 0);

    if (y + ROW_H <= area.y || y >= area.y + area.h) {
        return;
    }
    gfx_fill(area, (gfx_rect_t){16, y, area.w - 32, ROW_H - 4}, CARD);
    gfx_text(area, 32, y + 13, label, (int)strlen(label), INK, 1);
    gfx_text(area, area.w - 40 - gfx_text_width(right, (int)strlen(right), 0), y + 16, right,
             (int)strlen(right), right_color, 0);
}

/* A thin bar at the right shows where in a longer list the screen is. */
static void scroll_bar(void)
{
    const gfx_rect_t area = list_area();
    const int end = list_end();

    if (end == 0) {
        return;
    }
    const int length = area.h * area.h / (area.h + end);
    const int top = area.y + (area.h - length) * *list_scroll() / end;
    gfx_fill(area, (gfx_rect_t){area.w - 9, top + 2, 5, length - 4}, GREY);
}

static void button(int x, const char *label, uint16_t color)
{
    gfx_fill(gfx_screen(), (gfx_rect_t){x, BUTTON_Y, 240, BUTTON_H}, color);
    centred(x + 120, BUTTON_Y + 14, label, WHITE, 1);
}

static void draw(void)
{
    static const char *const titles[] = {"Menu", "Uninstall", "Uninstall", "Install from",
                                         "Choose a Pod", "Install", "Menu"};
    const gfx_rect_t all = gfx_screen();

    if (!dirty) {
        return;
    }
    dirty = false;
    gfx_fill(all, all, PAPER);
    gfx_fill(all, (gfx_rect_t){0, 0, all.w, BAR_H}, INK);
    centred(all.w / 2, 11, titles[screen], WHITE, 1);
    if (screen != MESSAGE) {
        text(20, 11, screen == MENU ? "Close" : "Back", BLUE, 1);
    }

    switch (screen) {
    case MENU:
        row(0, "Install", "from SD card or USB drive", GREY);
        row(1, "Uninstall", "remove an app", GREY);
        {
            char amount[16], whole[16], line[64];
            size_text(amount, sizeof amount, free_bytes);
            size_text(whole, sizeof whole, port_pod_store_count() * block_size());
            snprintf(line, sizeof line, "%s free of %s for apps", amount, whole);
            centred(all.w / 2, 210, line, INK, 1);
            size_text(amount, sizeof amount, largest_free);
            snprintf(line, sizeof line, "Largest app that fits now: %s", amount);
            centred(all.w / 2, 250, line, GREY, 0);
        }
        break;
    case REMOVE_LIST: {
        char name[KPOD_NAME_LEN];
        scroll_by(0); /* the list may have become shorter */
        for (int i = 0; i < (int)place_count; i++) {
            if (pod_name(places[i], name)) {
                row(i, name, "Remove", RED);
            }
        }
        scroll_bar();
        if (place_count == 0) {
            centred(all.w / 2, 200, "No apps installed", GREY, 1);
        }
        break;
    }
    case SOURCES:
        for (uint32_t i = 0; i < port_media_count(); i++) {
            row((int)i, port_media_name(i), "Open", BLUE);
        }
        break;
    case BROWSE:
        for (int i = 0; i < shown_count; i++) {
            row(i, shown[i].name, shown[i].is_dir ? "Folder" : "Pod", shown[i].is_dir ? GREY : BLUE);
        }
        scroll_bar();
        if (shown_count == 0) {
            centred(all.w / 2, 200, "No folders or .kpod files here", GREY, 1);
        }
        break;
    case REMOVE_ASK:
    case INSTALL_ASK:
        centred(all.w / 2, 160, line1, INK, 1);
        centred(all.w / 2, 210, line2, GREY, 0);
        button(130, "Cancel", GREY);
        button(430, screen == REMOVE_ASK ? "Remove" : "Install",
               screen == REMOVE_ASK ? RED : BLUE);
        break;
    case MESSAGE:
        centred(all.w / 2, 160, line1, INK, 1);
        centred(all.w / 2, 210, line2, GREY, 0);
        button(280, "OK", BLUE);
        break;
    }
    gfx_present();
}

void manage_draw(void) { draw(); }

void manage_open(void)
{
    memset(&finger, 0, sizeof finger);
    finger.down = true; /* the touch that opened the Menu is not one of its own */
    show(MENU);
}

/* Returns from a message, or after "Back". */
static void go(screen_t to)
{
    show(to);
    if (to == MENU || to == SOURCES) {
        port_media_close(media);
    }
    if (to == REMOVE_LIST) {
        find_pods();
    } else if (to == BROWSE) {
        list_folder();
    }
}

bool manage_tap(int x, int y)
{
    const int width = gfx_screen().w;
    const bool list = screen == REMOVE_LIST || screen == BROWSE;
    const int down = y - ROW_TOP + (list ? *list_scroll() : 0);
    const int item = y >= BAR_H && down >= 0 ? down / ROW_H : -1;
    const bool buttons = y >= BUTTON_Y && y < BUTTON_Y + BUTTON_H;

    if (screen != MESSAGE && y < BAR_H && x < 140) {
        switch (screen) {
        case MENU:
            port_media_close(media);
            return false;
        case REMOVE_ASK:
            go(REMOVE_LIST);
            break;
        case INSTALL_ASK:
            go(BROWSE);
            break;
        case BROWSE:
            if (depth > 0) {
                depth--;
                browse_scroll = 0;
                go(BROWSE);
            } else {
                go(SOURCES);
            }
            break;
        default:
            go(MENU);
            break;
        }
        return true;
    }
    switch (screen) {
    case MENU:
        if (item == 0) {
            go(SOURCES);
        } else if (item == 1) {
            remove_scroll = 0;
            go(REMOVE_LIST);
        }
        break;
    case REMOVE_LIST: {
        char name[KPOD_NAME_LEN];
        if (item >= 0 && item < (int)place_count && pod_name(places[item], name)) {
            chosen = places[item];
            snprintf(line1, sizeof line1, "Remove %.31s?", name);
            snprintf(line2, sizeof line2, "You can install it again from its .kpod file.");
            show(REMOVE_ASK);
        }
        break;
    }
    case SOURCES:
        if (item >= 0 && item < (int)port_media_count()) {
            open_source((uint32_t)item);
        }
        break;
    case BROWSE:
        if (item >= 0 && item < shown_count) {
            const fat_entry_t entry = shown[item];
            if (!entry.is_dir) {
                open_file(&entry);
            } else if (depth + 1 < DEPTH) {
                folder[++depth] = entry.cluster;
                browse_scroll = 0;
                go(BROWSE);
            }
        }
        break;
    case REMOVE_ASK:
    case INSTALL_ASK:
        if (buttons && x >= 130 && x < 370) {
            go(screen == REMOVE_ASK ? REMOVE_LIST : BROWSE);
        } else if (buttons && x >= 430 && x < width - 130) {
            if (screen == REMOVE_ASK) {
                remove_pod();
            } else {
                install();
            }
        }
        break;
    case MESSAGE:
        if (buttons && x >= 280 && x < 520) {
            go(after);
        }
        break;
    }
    return width > 0;
}

bool manage_touch(bool down, int x, int y)
{
    const bool list = screen == REMOVE_LIST || screen == BROWSE;
    const bool was = finger.down;
    bool stay = true;

    finger.down = down;
    if (down && !was) {
        const bool moving = finger.speed != 0; /* this touch only stops the list */
        finger.speed = 0;
        finger.tracking = list && y >= BAR_H;
        finger.dragged = moving;
        finger.x = x;
        finger.y = finger.last = y;
        if (!finger.tracking) {
            stay = manage_tap(x, y); /* buttons and the title bar act at once */
        }
    } else if (down && finger.tracking) {
        finger.dragged = finger.dragged || y - finger.y > DRAG_MIN || finger.y - y > DRAG_MIN;
        if (finger.dragged) {
            finger.speed = finger.last - y;
            scroll_by(finger.speed);
            finger.last = y;
        }
    } else if (!down && finger.tracking) {
        finger.tracking = false;
        if (!finger.dragged) {
            stay = manage_tap(finger.x, finger.y); /* a list row acts when the finger lifts */
        }
    } else if (!down && list && finger.speed != 0) {
        scroll_by(finger.speed);
        finger.speed -= finger.speed / 10 + (finger.speed > 0 ? 1 : finger.speed < 0 ? -1 : 0);
    }
    return stay;
}
