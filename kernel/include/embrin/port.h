/* Driver interface: what every port provides to the kernel. Versioned and append-only. */
#ifndef EMBRIN_PORT_H
#define EMBRIN_PORT_H

#include <stdbool.h>
#include <stdint.h>

/* Writes one line to the system log. */
void port_log(const char *line);
/* Toggles the "system alive" indicator. */
void port_heartbeat(void);
/* Returns the RAM area a running Pod gets for its stack, variables and heap. */
void port_pod_memory(uint8_t **base, uint32_t *size);
/* Returns the KPOD_ARCH_* value this CPU runs. */
uint16_t port_pod_arch(void);
/* Tells the port which OS task must run sandboxed; NULL for none. */
void port_pod_task(const void *task);

/* Returns the RGB565 frame being drawn (stride = width); it is not yet visible. */
uint16_t *port_display_buffer(uint16_t *width, uint16_t *height);
/* Shows the drawn frame; the next buffer starts with the same contents. */
void port_display_present(void);
/* True once for each new touch, with its screen position. */
bool port_touch(uint16_t *x, uint16_t *y);
/* Returns the next developer console character, or -1 if there is none. */
int port_console_getc(void);
/* Number of places a Pod image can be stored. */
uint32_t port_pod_store_count(void);
/* Returns Pod flash place number index, readable and executable there, and its size. */
uint8_t *port_pod_store(uint32_t index, uint32_t *size);
/* Lets the Pod task run code (read only) from one flash place and use at least ram_size bytes
 * of the Pod RAM; returns how many bytes it can use. code NULL removes all Pod access. */
uint32_t port_pod_protect(const void *code, uint32_t code_size, uint32_t ram_size);
/* True while the screen is touched, with the position. */
bool port_touch_state(uint16_t *x, uint16_t *y);
/* Fills the structure of a KG_SENSOR_, starting its driver if needed; false if not available. */
bool port_sensor_read(uint32_t id, void *out);
/* Shuts down every sensor that was started. */
void port_sensors_stop(void);
/* Like port_display_present, when only these rows were drawn since the last one.
 * rows 0 only swaps: the caller must repaint everything it drew before it next draws elsewhere. */
void port_display_present_rows(uint16_t y, uint16_t rows);
/* Returns the area a running Pod gets, besides its RAM, to draw its frame in. */
void port_pod_frame(uint8_t **base, uint32_t *size);
/* Erases one Pod place. Refuses a place that holds anything but a Pod. No Pod may be running. */
bool port_pod_store_erase(uint32_t index);
/* Erases a place, writes a Pod image there and reads it back. Same rule as above. */
bool port_pod_store_write(uint32_t index, const uint8_t *image, uint32_t size);
/* Number of places Pods can be installed from, such as a memory card. */
uint32_t port_media_count(void);
/* The name of a source, for the screen. */
const char *port_media_name(uint32_t media);
/* Makes a source ready; returns NULL, or why it cannot be used. */
const char *port_media_open(uint32_t media);
/* Reads one 512-byte sector of an opened source. */
bool port_media_read(uint32_t media, uint32_t sector, uint8_t *buffer);
/* Stops a source that was opened, when nothing more will be read from it. */
void port_media_close(uint32_t media);
/* Returns a large RAM area for loading a .kpod file before it is written. A Pod place is one
 * erase block; an image may fill several, and port_pod_store gives the room to the end. */
void port_staging(uint8_t **base, uint32_t *size);

/* A driver the port offers; embrin.cfg switches it by name. */
typedef struct {
    const char *name;
    const char *pins; /* the pins only it uses, separated by spaces; "" for none */
    bool default_on;  /* used when embrin.cfg does not say */
} port_driver_t;

/* Driver number index, or NULL past the last one. */
const port_driver_t *port_driver(uint32_t index);
/* Enables a driver (speed 0: its default). It takes no RAM or pins until a Pod uses it. */
bool port_driver_start(uint32_t index, uint32_t speed, bool loopback);
/* Copy 0 or 1 of embrin.cfg in flash and the room it has, or NULL. */
const uint8_t *port_config(uint32_t copy, uint32_t *size);
/* One KG_IO_ operation. The kernel has checked the buffers. Negative if it cannot be done. */
int32_t port_io(uint32_t op, uint32_t channel, uint32_t arg, const uint8_t *tx, uint32_t tx_len,
                uint8_t *rx, uint32_t rx_len);
/* Stops whatever port_io started. */
void port_io_stop(void);

/* The file area: returns how many blocks of *block_size bytes it has, 0 if none. */
uint32_t port_fs_blocks(uint32_t *block_size);
/* Reads from a block of the file area. */
bool port_fs_read(uint32_t block, uint32_t offset, void *buffer, uint32_t size);
/* Programs erased bytes of a block (even offset and size); data must be in RAM. */
bool port_fs_program(uint32_t block, uint32_t offset, const void *data, uint32_t size);
/* Erases one block of the file area. */
bool port_fs_erase(uint32_t block);
/* The large memory a Pod may ask for: where it is and how big; size 0 if there is none. */
void port_pod_big(uint8_t **base, uint32_t *size);
/* Lets the Pod task read and write it; port_pod_protect(NULL, ...) takes it away again. */
void port_pod_big_open(void);
/* Number of erase blocks of the whole external flash, for erasing all of it. */
uint32_t port_flash_blocks(void);
/* Erases block number index, whatever it holds, unless it is blank already. No Pod may be
 * running. Only for the user's own "erase all" in the Menu. */
bool port_flash_erase_block(uint32_t index);

/* Reads count 512-byte sectors of an opened source in one go. */
bool port_media_read_many(uint32_t media, uint32_t sector, uint8_t *buffer, uint32_t count);
/* Starts 48 kHz 16-bit stereo output; false if there is no sound or it is switched off. */
bool port_audio_start(void);
/* Queues up to frames stereo frames; returns how many were taken. */
uint32_t port_audio_write(const int16_t *samples, uint32_t frames);
/* Frames of queued sound played since port_audio_start. */
uint32_t port_audio_played(void);
void port_audio_pause(bool paused);
/* 0 to 100. */
void port_audio_volume(uint32_t percent);
void port_audio_stop(void);
/* Decodes a JPEG into the drawing canvas at (x, y), no larger than max_w by max_h; returns
 * (width << 16) | height, or -1. */
int32_t port_picture_decode(const uint8_t *jpeg, uint32_t len, uint32_t x, uint32_t y,
                            uint32_t max_w, uint32_t max_h);

#endif
