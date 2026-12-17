/* Sound Meter: loudness, waveform and frequency bars from the board's microphone. */
#include <math.h>
#include <stdio.h>

#include "pg.h"

#define N KG_SOUND_SAMPLES
#define BARS 32
#define FLOOR_DB (-72.0f) /* left end of the scale, relative to full scale */

static kg_sound_t sound;
static float re[N], im[N], bars[BARS], level = FLOOR_DB, peak = FLOOR_DB;
static int peak_age;

/* In-place radix-2 transform of the N values in re and im. */
static void fft(void)
{
    for (unsigned i = 1, j = 0; i < N; i++) {
        unsigned bit = N >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j |= bit;
        if (i < j) {
            float t = re[i];
            re[i] = re[j];
            re[j] = t;
        }
    }
    for (unsigned len = 2; len <= N; len <<= 1) {
        float angle = -6.2831853f / (float)len, wr = cosf(angle), wi = sinf(angle);
        for (unsigned i = 0; i < N; i += len) {
            float r = 1.0f, m = 0.0f;
            for (unsigned k = 0; k < len / 2; k++) {
                unsigned a = i + k, b = a + len / 2;
                float tr = re[b] * r - im[b] * m, ti = re[b] * m + im[b] * r;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
                float next = r * wr - m * wi;
                m = r * wi + m * wr;
                r = next;
            }
        }
    }
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void analyse(void)
{
    float mean = 0.0f, power = 0.0f;

    for (int i = 0; i < N; i++) {
        mean += (float)sound.samples[i];
    }
    mean /= N;
    for (int i = 0; i < N; i++) {
        float v = ((float)sound.samples[i] - mean) / 32768.0f;
        power += v * v;
        re[i] = v * (0.5f - 0.5f * cosf(6.2831853f * (float)i / (N - 1)));
        im[i] = 0.0f;
    }
    float db = 10.0f * log10f(power / N + 1e-9f);
    level += (db - level) * (db > level ? 0.6f : 0.15f);
    if (level > peak || ++peak_age > 60) {
        peak = level;
        peak_age = 0;
    }
    fft();
    int bin = 1;
    for (int b = 0; b < BARS; b++) {
        /* Wider groups towards the high frequencies. */
        int end = (int)powf(N / 2.0f, (float)(b + 1) / BARS);
        end = end <= bin ? bin + 1 : end;
        float best = 0.0f;
        for (; bin < end && bin < N / 2; bin++) {
            float m = re[bin] * re[bin] + im[bin] * im[bin];
            best = m > best ? m : best;
        }
        float v = clamp01((10.0f * log10f(best / (N * N / 16.0f) + 1e-9f) + 80.0f) / 60.0f);
        bars[b] = v > bars[b] ? v : bars[b] * 0.82f;
    }
}

static uint16_t heat(float t)
{
    return t < 0.6f ? PG_RGB(60, 220, 180) : t < 0.82f ? PG_RGB(255, 205, 70) : PG_RGB(255, 90, 100);
}

static void draw(bool ok)
{
    char text[40];

    pg_background(PG_RGB(20, 18, 44), PG_RGB(4, 6, 18));
    pg_round(16, 12, 388, 196, 18, PG_RGB(34, 32, 70), PG_RGB(18, 18, 44), 255);
    pg_round(420, 12, 364, 196, 18, PG_RGB(34, 32, 70), PG_RGB(18, 18, 44), 255);

    /* Dial: 36 ticks from quiet to loud. */
    float fill = clamp01((level - FLOOR_DB) / -FLOOR_DB);
    float held = clamp01((peak - FLOOR_DB) / -FLOOR_DB);
    for (int i = 0; i <= 36; i++) {
        float t = (float)i / 36.0f, a = -2.0f + 4.0f * t, s = sinf(a), c = -cosf(a);
        uint16_t color = t <= fill && fill > 0.0f ? heat(t) : PG_RGB(64, 66, 104);
        pg_line(210 + s * 78, 116 + c * 78, 210 + s * 96, 116 + c * 96, 6.0f, color);
    }
    pg_circle(210 + sinf(-2.0f + 4.0f * held) * 87, 116 - cosf(-2.0f + 4.0f * held) * 87, 5.0f,
              PG_WHITE, 255);
    snprintf(text, sizeof text, "%d", (int)lroundf(level));
    pg_text_centred(210, 96, 48, PG_WHITE, text);
    pg_text_centred(210, 158, 16, PG_RGB(150, 150, 210), "DB FULL SCALE");

    pg_text(436, 22, 16, PG_RGB(150, 150, 210), "WAVEFORM");
    float mean = 0.0f, biggest = 600.0f;
    for (int i = 0; i < N; i++) {
        mean += (float)sound.samples[i] / N;
    }
    for (int i = 0; i < N; i++) {
        float v = fabsf((float)sound.samples[i] - mean);
        biggest = v > biggest ? v : biggest;
    }
    float last = 118.0f;
    for (int i = 0; i < 170; i++) {
        float y = 118.0f - ((float)sound.samples[i * 3] - mean) / biggest * 74.0f;
        if (i > 0) {
            pg_line(432.0f + (float)(i - 1) * 2.0f, last, 432.0f + (float)i * 2.0f, y, 2.5f,
                    PG_RGB(90, 220, 255));
        }
        last = y;
    }

    for (int b = 0; b < BARS; b++) {
        int h = 6 + (int)(bars[b] * 180.0f), x = 18 + b * 24;
        pg_round(x, 418 - h, 19, h, 6, heat(bars[b]), PG_RGB(60, 60, 160), 255);
    }
    pg_text(20, 220, 16, PG_RGB(150, 150, 210), "LOW");
    pg_text(PG_W - 20 - pg_text_width(16, "HIGH"), 220, 16, PG_RGB(150, 150, 210), "HIGH");
    if (!ok) {
        pg_text_centred(400, 250, 28, PG_RGB(255, 90, 100), "NO MICROPHONE");
    }
    pg_show();
}

int pod_main(void)
{
    int skip = 4; /* the microphone needs a moment to settle */

    for (;;) {
        (void)pg_frame(40);
        bool ok = kg_sensor(KG_SENSOR_SOUND, &sound) == 0;
        if (ok && skip == 0) {
            analyse();
        } else if (skip > 0) {
            skip--;
        }
        draw(ok);
    }
}
