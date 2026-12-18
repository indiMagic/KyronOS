/* Movie Player: plays movies from an SD card or USB drive: motion JPEG .avi files, and .emv
 * files made from any video with tools/movie.py. The sound sets the pace, or the clock if
 * there is none; a picture that is late is skipped. Tap the middle of the picture to pause, or
 * its left or right side to go back or on by ten seconds. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "embrin/kgate.h"
#include "pg.h"

#define ROWS 5
#define ROW_Y 80
#define ROW_H 64
#define JPEG_MAX (512U * 1024U)
#define SOUND_MAX (256U * 1024U)  /* the sound that comes with one picture */
#define AHEAD 16U                 /* pictures read before they are due: half a second */
#define FIFO (1024U * 1024U)      /* sound read and not yet queued; a power of two */

typedef struct {
    char magic[4];
    uint16_t width, height, fps, fps_den;
    uint32_t frames, rate, sound_frames, largest, reserved;
} header_t;

static uint8_t *sound_buffer, *jpeg_buffer; /* in the large memory */
static uint8_t *pictures, *fifo;             /* AHEAD x JPEG_MAX, and FIFO bytes */
static uint32_t presses;                    /* touches already seen */
static int volume = 60;
static int full;                            /* the bar is hidden */
#define SKIP_US 10000000U

static int tapped(int *x, int *y)
{
    const uint32_t t = kg_touch();

    if (KG_TOUCH_PRESS(t) == presses) {
        return 0;
    }
    presses = KG_TOUCH_PRESS(t);
    if (!KG_TOUCH_DOWN(t)) {
        return 0;
    }
    *x = KG_TOUCH_X(t);
    *y = KG_TOUCH_Y(t);
    return 1;
}

static int read_all(void *to, uint32_t len)
{
    uint8_t *p = to;

    while (len > 0) {
        const int32_t n = kg_media_read(p, len);
        if (n <= 0) {
            return 0;
        }
        p += n;
        len -= (uint32_t)n;
    }
    return 1;
}

static void button(int x, int y, int w, const char *text, uint16_t color)
{
    pg_round(x, y, w, 48, 12, color, color, 255);
    pg_text_centred(x + w / 2, y + 12, 22, PG_WHITE, text);
}

/* ---- playing ---- */

typedef struct {
    uint32_t pictures;   /* how many, as the file says */
    uint32_t us;         /* microseconds from one picture to the next */
    uint32_t width, height;
    uint32_t channels;   /* 16-bit sound at KG_AUDIO_RATE: 1 or 2; 0 for none */
    int avi;
    uint32_t at;         /* AVI: the position in the file */
    uint32_t data, size; /* where the pictures and sound begin, and the file's size */
} movie_t;

typedef struct {
    uint32_t sound, jpeg; /* bytes in the two buffers */
} piece_t;

static uint32_t le32(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int skip(movie_t *m, uint32_t bytes)
{
    m->at += bytes + (bytes & 1U); /* AVI chunks start on even positions */
    return kg_media_seek(m->at) == 0;
}

static int take(movie_t *m, void *to, uint32_t len)
{
    if (!read_all(to, len)) {
        return 0;
    }
    m->at += len;
    return 1;
}

/* The next chunk of pictures or sound; lists are entered and everything else is passed over.
 * With "header", it stops at the list that holds them and returns "movi". */
static int avi_chunk(movie_t *m, uint8_t id[4], uint32_t *len, int header)
{
    static int sound_stream; /* the stream being described is a sound stream */
    uint8_t head[8], data[40];

    while (take(m, head, sizeof head)) {
        const uint32_t n = le32(head + 4);
        if (memcmp(head, "LIST", 4) == 0 || memcmp(head, "RIFF", 4) == 0) {
            if (!take(m, data, 4)) {
                return 0;
            }
            if (header && memcmp(data, "movi", 4) == 0) {
                memcpy(id, data, 4);
                return 1;
            }
            if (memcmp(data, "hdrl", 4) == 0 || memcmp(data, "strl", 4) == 0 ||
                memcmp(data, "movi", 4) == 0 || memcmp(data, "rec ", 4) == 0 ||
                memcmp(data, "AVIX", 4) == 0) {
                continue; /* what is inside follows */
            }
            if (n < 4U || !skip(m, n - 4U)) {
                return 0;
            }
            continue;
        }
        if (!header && (memcmp(head + 2, "dc", 2) == 0 || memcmp(head + 2, "db", 2) == 0 ||
                        memcmp(head + 2, "wb", 2) == 0)) {
            memcpy(id, head, 4);
            *len = n;
            return 1;
        }
        if (header && (memcmp(head, "avih", 4) == 0 || memcmp(head, "strh", 4) == 0 ||
                       memcmp(head, "strf", 4) == 0)) {
            const uint32_t next = m->at + n + (n & 1U);
            const uint32_t read = n < sizeof data ? n : sizeof data;
            if (!take(m, data, read)) {
                return 0;
            }
            if (head[0] == 'a' && read >= 40U) {
                m->us = le32(data);
                m->pictures = le32(data + 16);
                m->width = le32(data + 32);
                m->height = le32(data + 36);
            } else if (head[3] == 'h') {
                sound_stream = memcmp(data, "auds", 4) == 0;
            } else if (sound_stream && read >= 16U) {
                const uint32_t tag = data[0] | (data[1] << 8), channels = data[2];
                const int usable = tag == 1U && data[14] == 16 && le32(data + 4) == KG_AUDIO_RATE &&
                                   (channels == 1U || channels == 2U);
                m->channels = usable ? channels : 0U;
                char line[64];
                snprintf(line, sizeof line, "sound: format %lu, %lu channels, %lu Hz, %u bits",
                         (unsigned long)tag, (unsigned long)channels, (unsigned long)le32(data + 4),
                         data[14]);
                (void)kg_log(line, (uint32_t)strlen(line));
            }
            m->at = next;
            if (kg_media_seek(m->at) != 0) {
                return 0;
            }
        } else if (!skip(m, n)) {
            return 0;
        }
    }
    return 0;
}

/* Reads the start of the movie; returns NULL, or why it cannot be played. */
static const char *open_movie(movie_t *m)
{
    header_t h;
    uint8_t id[4];
    uint32_t n;

    memset(m, 0, sizeof *m);
    if (!read_all(h.magic, 4)) {
        return "The file is empty";
    }
    if (memcmp(h.magic, "RIFF", 4) == 0) {
        uint8_t start[8];
        m->avi = 1;
        m->at = 4;
        if (!take(m, start, sizeof start) || memcmp(start + 4, "AVI ", 4) != 0 ||
            !avi_chunk(m, id, &n, 1) || m->us == 0) {
            return "This AVI file cannot be read";
        }
        m->data = m->at;
    } else {
        if (memcmp(h.magic, "EMV1", 4) != 0 || !read_all((uint8_t *)&h + 4, sizeof h - 4) ||
            h.fps == 0 || h.rate != KG_AUDIO_RATE) {
            return "This is not a movie this player knows";
        }
        m->us = 1000000U / h.fps;
        m->pictures = h.frames;
        m->width = h.width;
        m->height = h.height;
        m->channels = 2;
        m->data = sizeof h;
    }
    if (m->width == 0 || m->width > PG_W || m->height == 0 || m->height > 480U ||
        m->width % 16U != 0 || m->height % 16U != 0) {
        return "The picture must be at most 800x480, in steps of 16";
    }
    return m->us < 33000U || m->pictures == 0 ? "At most 30 pictures a second" : 0;
}

/* Reads the next picture and the sound that comes with it; 1, 0 at the end, -1 if damaged. */
static int next_piece(movie_t *m, piece_t *p)
{
    p->sound = p->jpeg = 0;
    if (!m->avi) {
        uint32_t chunk[2];
        if (!read_all(chunk, sizeof chunk) || chunk[0] > SOUND_MAX || chunk[1] > JPEG_MAX ||
            !read_all(sound_buffer, chunk[0]) || !read_all(jpeg_buffer, (chunk[1] + 3U) & ~3U)) {
            return -1;
        }
        p->sound = chunk[0];
        p->jpeg = chunk[1];
        return 1;
    }
    for (;;) {
        uint8_t id[4];
        uint32_t n;
        if (!avi_chunk(m, id, &n, 0)) {
            return 0;
        }
        if (id[2] == 'w') {
            /* Sound is gathered until the picture it goes with. */
            if (m->channels != 0 && n <= SOUND_MAX - p->sound) {
                if (!take(m, sound_buffer + p->sound, n)) {
                    return -1;
                }
                p->sound += n;
                m->at += n & 1U;
                if ((n & 1U) != 0 && kg_media_seek(m->at) != 0) {
                    return -1;
                }
            } else if (!skip(m, n)) {
                return -1;
            }
            continue;
        }
        if (n > JPEG_MAX || !take(m, jpeg_buffer, n)) {
            return -1;
        }
        m->at += n & 1U;
        if (kg_media_seek(m->at) != 0) {
            return -1;
        }
        p->jpeg = n; /* 0 repeats the picture before */
        return 1;
    }
}

/* Whether a picture and the sound before it start at p, with "len" bytes to look at. */
static int starts_here(const movie_t *m, const uint8_t *p, uint32_t len)
{
    if (len < 16U) {
        return 0;
    }
    const uint32_t first = le32(p), second = le32(p + 4);
    if (m->avi) { /* "##dc", size, JPEG */
        return p[2] == 'd' && p[3] == 'c' && p[0] >= '0' && p[0] <= '9' && second >= 4U &&
               second <= JPEG_MAX && p[8] == 0xFF && p[9] == 0xD8;
    }
    return first <= SOUND_MAX && first % 4U == 0 && second >= 4U && second <= JPEG_MAX &&
           first + 10U <= len && p[8U + first] == 0xFF && p[9U + first] == 0xD8;
}

/* Goes to about picture "target": the place in the file is judged by its share of the whole,
 * and reading starts at the next picture found there. Returns 0 if none is found. */
static int seek_to(movie_t *m, uint32_t target)
{
    uint32_t at = m->data + (uint32_t)((uint64_t)(m->size - m->data) * target / m->pictures);

    at &= ~3U;
    at = at < m->data ? m->data : at;
    if (target != 0) {
        if (kg_media_seek(at) != 0) {
            return 0;
        }
        const int32_t len = kg_media_read(sound_buffer, SOUND_MAX);
        uint32_t i = 0;
        while (len > 0 && i < (uint32_t)len && !starts_here(m, sound_buffer + i, (uint32_t)len - i)) {
            i += m->avi ? 2U : 4U;
        }
        if (len <= 0 || i >= (uint32_t)len) {
            return 0;
        }
        at += i;
    }
    m->at = at;
    return kg_media_seek(at) == 0;
}

static void controls(uint32_t frame, const movie_t *m)
{
    const uint32_t at = (uint32_t)((uint64_t)frame * m->us / 1000000U);
    const uint32_t all = (uint32_t)((uint64_t)m->pictures * m->us / 1000000U);
    const uint32_t shown = frame < m->pictures ? frame : m->pictures;
    char line[40];

    pg_rect(16, 344, 768, 88, PG_CARD);
    pg_rect(32, 356, 736, 4, PG_RAISED);
    pg_rect(32, 356, (int)(736U * (uint64_t)shown / m->pictures), 4, PG_BLUE);
    button(32, 372, 76, "Stop", PG_RED);
    button(116, 372, 84, "Play", PG_BLUE);
    button(208, 372, 72, "-10s", PG_RAISED);
    button(288, 372, 72, "+10s", PG_RAISED);
    button(368, 372, 72, "Full", full ? PG_BLUE : PG_RAISED);
    snprintf(line, sizeof line, "%lu:%02lu / %lu:%02lu", (unsigned long)(at / 60U),
             (unsigned long)(at % 60U), (unsigned long)(all / 60U), (unsigned long)(all % 60U));
    pg_text_centred(515, 385, 20, PG_GREY, line);
    button(592, 372, 40, "-", PG_RAISED);
    snprintf(line, sizeof line, "%d%%", volume);
    pg_text_centred(676, 385, 20, PG_WHITE, line);
    button(720, 372, 44, "+", PG_RAISED);
    pg_show_rect(16, 344, 768, 88);
}

/* Puts a picture in the middle of the screen; negative if it cannot be decoded. */
static int32_t show_picture(const movie_t *m, const uint8_t *jpeg, uint32_t len)
{
    const int height = full ? 480 : PG_H;

    return kg_picture(jpeg, len, (PG_W - (int)m->width) / 2, (height - (int)m->height) / 2);
}

/* Hides or brings back the bar; the screen is black afterwards. */
static void set_full(int on)
{
    full = on;
    (void)kg_screen_full(on);
    pg_rect(0, 0, PG_W, PG_H, PG_BLACK);
    pg_show();
}

#define STOP (-2147483647) /* what pause_menu returns, besides pictures to move by */

/* Waits while paused; returns STOP, 0 to carry on, or how many pictures to move by. */
static int pause_menu(uint32_t frame, const movie_t *m, const uint8_t *jpeg, uint32_t len)
{
    const int skip = (int)(SKIP_US / m->us);
    int x, y, result;

    (void)kg_audio_pause(1);
    controls(frame, m);
    for (;;) {
        kg_sleep_ms(30);
        if (!tapped(&x, &y)) {
            continue;
        }
        if (y >= 344 && y < 372 && x >= 32 && x < 768) { /* the progress bar */
            result = (int)((uint64_t)m->pictures * (uint32_t)(x - 32) / 736U) - (int)frame;
            result = result != 0 ? result : 1;
        } else if (y >= 372 && y < 432 && x >= 32 && x < 108) {
            result = STOP;
        } else if (y >= 372 && y < 432 && x >= 208 && x < 280) {
            result = -skip;
        } else if (y >= 372 && y < 432 && x >= 288 && x < 360) {
            result = skip;
        } else if (y >= 372 && y < 432 && x >= 368 && x < 440) {
            if (m->height <= PG_H) { /* a taller picture only fits without the bar */
                set_full(!full);
                if (len != 0) {
                    (void)show_picture(m, jpeg, len);
                }
                controls(frame, m);
            }
            continue;
        } else if (y >= 372 && y < 432 && x >= 592 && x < 632) {
            volume = volume >= 10 ? volume - 10 : 0;
            (void)kg_audio_volume((uint32_t)volume);
            controls(frame, m);
            continue;
        } else if (y >= 372 && y < 432 && x >= 720) {
            volume = volume <= 90 ? volume + 10 : 100;
            (void)kg_audio_volume((uint32_t)volume);
            controls(frame, m);
            continue;
        } else {
            result = 0; /* Play, or a tap on the picture */
        }
        pg_rect(16, 344, 768, 88, PG_BLACK);
        pg_show_rect(16, 344, 768, 88);
        if (result == 0) {
            (void)kg_audio_pause(0);
        }
        return result;
    }
}

/* Sound goes from the file into the FIFO, and from there to the system as it has room. */
static uint32_t fifo_head, fifo_tail; /* bytes in and out */

static void fifo_put(const uint8_t *from, uint32_t bytes)
{
    const uint32_t at = fifo_head % FIFO;
    const uint32_t first = bytes < FIFO - at ? bytes : FIFO - at;

    memcpy(fifo + at, from, first);
    memcpy(fifo, from + first, bytes - first);
    fifo_head += bytes;
}

/* Queues as much sound as there is room for, without waiting; returns the frames queued. */
static uint32_t pump_sound(const movie_t *m)
{
    static int16_t pairs[2 * 512];
    const uint32_t frame = 2U * m->channels;
    uint32_t queued = 0;

    while (fifo_head - fifo_tail >= frame) {
        const uint32_t at = fifo_tail % FIFO;
        uint32_t count = (fifo_head - fifo_tail) / frame;
        const uint32_t run = (FIFO - at) / frame; /* up to the end of the FIFO */
        const int16_t *data = (const int16_t *)(const void *)(fifo + at);
        count = count < run ? count : run;
        count = count < 512U ? count : 512U;
        if (m->channels == 1U) { /* the one channel goes to both ears */
            for (uint32_t i = 0; i < count; i++) {
                pairs[2U * i] = pairs[2U * i + 1U] = data[i];
            }
            data = pairs;
        }
        const int32_t n = kg_audio_write(data, count);
        if (n <= 0) {
            break;
        }
        fifo_tail += (uint32_t)n * frame;
        queued += (uint32_t)n;
    }
    return queued;
}

/* Plays the movie that kg_media_play started; returns NULL, or why it could not. */
static const char *play(uint32_t size)
{
    movie_t m;
    const char *error = open_movie(&m);

    if (error != 0) {
        return error;
    }
    m.size = size;
    set_full(full || m.height > PG_H);
    const int sound = m.channels != 0 && kg_audio_start(KG_AUDIO_RATE) == 0;
    if (sound) {
        (void)kg_audio_volume((uint32_t)volume);
    }
    uint32_t start = kg_time_ms();
    uint32_t dropped = 0, frame = 0, queued = 0, late_run = 0;
    uint32_t sizes[AHEAD], read = 0, base = 0; /* base: where playing last began */
    int x, y, going = 1, more = 1, started = 0;

    fifo_head = fifo_tail = 0;
    if (sound) {
        (void)kg_audio_pause(1); /* until enough has been read */
    }
    for (; going; frame++) {
        /* Read ahead, so that the sound never waits for a picture to be drawn. */
        while (more > 0 && read - frame < AHEAD && FIFO - (fifo_head - fifo_tail) >= SOUND_MAX) {
            piece_t p;
            jpeg_buffer = pictures + (read % AHEAD) * JPEG_MAX;
            more = read < m.pictures || m.avi ? next_piece(&m, &p) : 0;
            if (more <= 0) {
                break;
            }
            if (sound) {
                fifo_put(sound_buffer, p.sound);
                queued += pump_sound(&m);
            }
            sizes[read % AHEAD] = p.jpeg;
            read++;
        }
        if (frame == read) {
            error = more < 0 ? "The movie file ends too early or is damaged" : 0;
            break;
        }
        if (!started) {
            started = 1;
            if (sound) {
                (void)kg_audio_pause(0);
            }
            start = kg_time_ms();
        }
        const uint8_t *jpeg = pictures + (frame % AHEAD) * JPEG_MAX;
        const uint32_t jpeg_len = sizes[frame % AHEAD];
        if (tapped(&x, &y)) {
            const int skip = (int)(SKIP_US / m.us);
            int move = x < PG_W / 4 ? -skip : x >= 3 * PG_W / 4 ? skip : 0;
            if (move == 0) {
                const uint32_t before = kg_time_ms();
                move = pause_menu(frame, &m, jpeg, jpeg_len);
                start += kg_time_ms() - before;
            }
            going = move != STOP;
            if (going && move != 0) {
                int64_t target = (int64_t)frame + move;
                const int64_t last = (int64_t)m.pictures - 1000000 / (int64_t)m.us;
                target = target > last ? last : target;
                target = target < 0 ? 0 : target;
                if (!seek_to(&m, (uint32_t)target)) {
                    break; /* nothing there: the end of the movie */
                }
                if (sound) { /* starting again throws away the sound already queued */
                    (void)kg_audio_start(KG_AUDIO_RATE);
                    (void)kg_audio_volume((uint32_t)volume);
                    (void)kg_audio_pause(1);
                }
                fifo_head = fifo_tail = 0;
                queued = late_run = 0;
                more = 1;
                started = 0;
                read = base = (uint32_t)target;
                frame = (uint32_t)target - 1U; /* the loop adds one */
                continue;
            }
        }
        const uint64_t due = (uint64_t)(frame - base) * m.us; /* microseconds */
        uint64_t now;
        for (;;) {
            if (sound) {
                queued += pump_sound(&m);
            }
            const uint32_t played = sound ? (uint32_t)kg_audio_played() : 0U;
            now = sound ? (uint64_t)played * 1000000U / KG_AUDIO_RATE
                        : (uint64_t)(kg_time_ms() - start) * 1000U;
            /* Do not wait for sound that is still further on in the file. */
            if (now >= due || !going ||
                (sound && fifo_head == fifo_tail && queued <= played + 1024U)) {
                break;
            }
            kg_sleep_ms(2);
        }
        /* Late by more than two pictures: skip this one and catch up. A source that cannot
         * keep up still shows a picture now and then. */
        if (!going || jpeg_len == 0) {
            continue;
        }
        if (now < due + 2U * (uint64_t)m.us || late_run >= 5U) {
            late_run = 0;
            if (show_picture(&m, jpeg, jpeg_len) < 0) {
                error = "This picture cannot be decoded";
                break;
            }
        } else {
            dropped++;
            late_run++;
        }
    }
    (void)kg_audio_stop();
    const int keep = full; /* the next movie starts the same way */
    set_full(0);
    full = keep && m.height <= PG_H;
    char line[64];
    snprintf(line, sizeof line, "played %lu pictures, skipped %lu, %lu ms",
             (unsigned long)frame, (unsigned long)dropped, (unsigned long)(kg_time_ms() - start));
    (void)kg_log(line, (uint32_t)strlen(line));
    return error;
}

/* ---- choosing ---- */

static void list(uint32_t source, int32_t count, uint32_t first, const char *message)
{
    char name[KG_MEDIA_NAME_MAX + 1U];

    pg_background(PG_BLACK, PG_BLACK);
    button(20, 16, 160, "SD card", source == KG_MEDIA_SD ? PG_BLUE : PG_RAISED);
    button(196, 16, 160, "USB drive", source == KG_MEDIA_USB ? PG_BLUE : PG_RAISED);
    if (count > ROWS) {
        button(640, 16, 140, "More", PG_RAISED);
    }
    for (uint32_t i = 0; i < ROWS && (int32_t)(first + i) < count; i++) {
        const int y = ROW_Y + (int)i * ROW_H;
        if (kg_media_name(first + i, name) < 0) {
            continue;
        }
        pg_round(20, y, 760, ROW_H - 8, 12, PG_CARD, PG_CARD, 255);
        pg_text(40, y + 16, 22, PG_WHITE, name);
    }
    if (count == 0) {
        pg_text_centred(PG_W / 2, 170, 26, PG_WHITE, "No movies here");
        pg_text_centred(PG_W / 2, 220, 20, PG_GREY, "Motion JPEG .avi files play as they are.");
        pg_text_centred(PG_W / 2, 250, 20, PG_GREY, "Convert others: python tools/movie.py video.mp4");
    }
    if (message != 0) {
        pg_text_centred(PG_W / 2, count == 0 ? 320 : 404, 20, PG_ORANGE, message);
    }
    pg_show();
}

static const char *open_error(int32_t code)
{
    return code == KG_ERR_ABSENT ? "Nothing found. Put it in and tap the button again."
           : code == KG_ERR_FORMAT ? "It must be formatted as FAT32"
           : code == KG_ERR_OFF ? "Switched off in embrin.cfg"
                                : "It cannot be read";
}

int pod_main(void)
{
    uint32_t size = 0;
    uint8_t *big = kg_big_memory(&size);

    if (big == 0 || size < SOUND_MAX + FIFO + AHEAD * JPEG_MAX) {
        return 1;
    }
    sound_buffer = big;
    fifo = big + SOUND_MAX;
    pictures = fifo + FIFO;
    presses = KG_TOUCH_PRESS(kg_touch());

    uint32_t source = KG_MEDIA_SD, first = 0;
    int32_t count = 0;
    int reopen = 1;
    const char *message = 0;

    for (;;) {
        if (reopen) {
            reopen = 0;
            first = 0;
            pg_background(PG_BLACK, PG_BLACK);
            pg_text_centred(PG_W / 2, 200, 24, PG_GREY, "Looking for movies...");
            pg_show();
            count = kg_media_open(source);
            message = count < 0 ? open_error(count) : 0;
            count = count < 0 ? 0 : count;
            presses = KG_TOUCH_PRESS(kg_touch());
        }
        list(source, count, first, message);
        int x, y;
        while (!tapped(&x, &y)) {
            kg_sleep_ms(30);
        }
        if (y < 72 && x < 376) {
            source = x < 188 ? KG_MEDIA_SD : KG_MEDIA_USB;
            reopen = 1;
        } else if (y < 72 && x >= 640 && count > ROWS) {
            first = first + ROWS < (uint32_t)count ? first + ROWS : 0U;
        } else if (y >= ROW_Y && y < ROW_Y + ROWS * ROW_H) {
            const uint32_t index = first + (uint32_t)(y - ROW_Y) / ROW_H;
            if ((int32_t)index < count) {
                const int32_t length = kg_media_play(index);
                message = length < 0 ? "It cannot be read" : play((uint32_t)length);
                presses = KG_TOUCH_PRESS(kg_touch());
            }
        }
    }
}
