/* Shows Home, runs the tapped Pod sandboxed and stops it when it ends, faults,
 * hangs or the Home button is tapped (KRN-05, HOME-04). */
#include <stdio.h>
#include <string.h>

#include "graphics.h"
#include "home.h"
#include "kgate.h"
#include "kyron/kernel.h"
#include "kyron/port.h"
#include "os.h"
#include "pod_image.h"

#define PRIORITY_POD 1
#define PRIORITY_HEARTBEAT 2
#define PRIORITY_SUPERVISOR 3
#define WATCHDOG_MS 5000U /* longest a Pod may run without making a call */

static os_task_t supervisor_task, heartbeat_task, pod_task;
static uint64_t supervisor_stack[1024], heartbeat_stack[128];

/* The one pending event from the Pod; the Pod cannot run until it is handled. */
static volatile struct {
    bool fault;
    uint32_t number, a0, a1;
    uint32_t *result;
    const char *kind;
    uint32_t address, pc;
} event;

void kernel_pod_syscall_isr(uint32_t number, uint32_t a0, uint32_t a1, uint32_t *result)
{
    event.fault = false;
    event.number = number;
    event.a0 = a0;
    event.a1 = a1;
    event.result = result;
    os_signal_from_isr(&supervisor_task);
}

void kernel_pod_fault_isr(const char *kind, uint32_t address, uint32_t pc)
{
    event.fault = true;
    event.kind = kind;
    event.address = address;
    event.pc = pc;
    os_signal_from_isr(&supervisor_task);
}

#define TICK_MS 20U
#define RESCAN_MS 500U

/* A tap from the touch screen, or "tap X Y" on the developer console. */
static bool input_tap(int *x, int *y)
{
    static char line[24];
    static unsigned len;
    uint16_t tx, ty;
    int c;

    if (port_touch(&tx, &ty)) {
        char text[48];
        snprintf(text, sizeof text, "Touch at %u, %u", tx, ty);
        port_log(text);
        *x = tx;
        *y = ty;
        return true;
    }
    while ((c = port_console_getc()) >= 0) {
        if (c != '\r' && c != '\n') {
            if (len < sizeof line - 1) {
                line[len++] = (char)c;
            }
            continue;
        }
        line[len] = '\0';
        len = 0;
        if (sscanf(line, "tap %d %d", x, y) == 2) {
            return true;
        }
    }
    return false;
}

/* Checks a stored image without trusting it; NULL if it can be launched. */
static const char *stored_pod_error(uint32_t index, uint8_t **image, kpod_header_t *h)
{
    uint8_t *slot;
    uint32_t slot_size, room;

    port_pod_memory(&slot, &slot_size);
    *image = port_pod_store(index, &room);
    memcpy(h, *image, sizeof *h);
    if (h->magic != KPOD_MAGIC) {
        return "empty";
    }
    if (h->image_size > room) {
        return "too large for the store";
    }
    return kpod_check(*image, (uint32_t)(uintptr_t)slot, slot_size, port_pod_arch());
}

static void run_pod(uint32_t index)
{
    char name[KPOD_NAME_LEN];
    char line[128];
    kpod_header_t h;
    uint8_t *image, *slot;
    uint32_t slot_size;

    port_pod_memory(&slot, &slot_size);
    if (stored_pod_error(index, &image, &h) != NULL) {
        return;
    }
    memset(slot, 0, h.mem_size <= slot_size ? h.mem_size : slot_size);
    memcpy(slot, image, h.image_size);
    /* Check the copy that will run, not the stored one. */
    if (kpod_check(slot, (uint32_t)(uintptr_t)slot, slot_size, port_pod_arch()) != NULL) {
        port_log("Pod changed while loading");
        return;
    }
    memcpy(&h, slot, sizeof h);
    memcpy(name, h.name, sizeof name);
    const kgate_pod_t pod = {name, slot, (uint32_t)(uintptr_t)slot, h.mem_size};

    snprintf(line, sizeof line, "Loading Pod '%s': %lu bytes, %lu bytes RAM", name,
             (unsigned long)h.image_size, (unsigned long)h.mem_size);
    port_log(line);
    home_draw_pod_frame(name);
    gfx_present();

    os_signal_clear();
    port_pod_task(&pod_task);
    os_task_create(&pod_task, "pod", (void (*)(void *))(uintptr_t)h.entry,
                   slot + (h.mem_size - h.stack_size), h.stack_size, PRIORITY_POD);

    uint32_t last_run = os_time_ms();
    uint32_t wake_at = 0, last_frame = last_run;
    bool sleeping = false;

    for (;;) {
        if (os_signal_wait(TICK_MS)) {
            os_task_suspend(&pod_task);
            if (event.fault) {
                snprintf(line, sizeof line, "Pod '%s' stopped: %s at address 0x%08lX, pc 0x%08lX",
                         name, event.kind, (unsigned long)event.address, (unsigned long)event.pc);
                port_log(line);
                break;
            }
            uint32_t result, sleep_ms = 0;
            kgate_action_t action = kgate_call(&pod, event.number, event.a0, event.a1, &result,
                                               &sleep_ms);
            if (action == KGATE_END) {
                break;
            }
            *event.result = result;
            if (action == KGATE_SLEEP) {
                sleeping = true;
                wake_at = os_time_ms() + sleep_ms;
            } else {
                last_run = os_time_ms();
                os_task_resume(&pod_task);
            }
        }

        uint32_t now = os_time_ms();
        if (sleeping && (int32_t)(now - wake_at) >= 0) {
            sleeping = false;
            last_run = now;
            os_task_resume(&pod_task);
        } else if (!sleeping && now - last_run > WATCHDOG_MS) {
            snprintf(line, sizeof line, "Pod '%s' stopped: no response for %u ms", name,
                     (unsigned)WATCHDOG_MS);
            port_log(line);
            break;
        }
        if (now - last_frame >= TICK_MS) {
            int x, y;
            last_frame = now;
            if (input_tap(&x, &y) && home_hit_button(x, y)) {
                snprintf(line, sizeof line, "Pod '%s' closed with the Home button", name);
                port_log(line);
                break;
            }
            gfx_present();
        }
    }

    os_task_delete(&pod_task);
    port_pod_task(NULL);
}

/* Redraws Home if the stored Pods changed, or if forced. */
static void show_home(bool force)
{
    static char names[HOME_MAX_ICONS][KPOD_NAME_LEN];
    static uint32_t seen[HOME_MAX_ICONS];
    const char *shown[HOME_MAX_ICONS] = {0};
    bool changed = force;
    uint32_t count = port_pod_store_count();

    for (uint32_t i = 0; i < count && i < HOME_MAX_ICONS; i++) {
        kpod_header_t h;
        uint8_t *image;
        uint32_t id = stored_pod_error(i, &image, &h) == NULL ? h.crc32 : 0;
        if (id != seen[i]) {
            seen[i] = id;
            changed = true;
            if (id != 0) {
                char line[96];
                memcpy(names[i], h.name, KPOD_NAME_LEN);
                snprintf(line, sizeof line, "Home: '%.31s' in place %lu", names[i], (unsigned long)i);
                port_log(line);
            }
        }
        shown[i] = id != 0 ? names[i] : NULL;
    }
    if (changed) {
        home_draw(shown, "Tap an icon to start a Pod");
        gfx_present();
    }
}

static void supervisor(void *arg)
{
    (void)arg;
    uint32_t room;

    for (uint32_t i = 0; i < port_pod_store_count(); i++) {
        memset(port_pod_store(i, &room), 0, sizeof(kpod_header_t)); /* left from before the reset */
    }
    show_home(true);
    port_log("Kernel running; Home is shown");

    uint32_t last_scan = os_time_ms();
    for (;;) {
        int x, y;
        if (input_tap(&x, &y)) {
            int icon = home_hit_icon(x, y);
            uint8_t *image;
            kpod_header_t h;
            if (icon >= 0 && (uint32_t)icon < port_pod_store_count() &&
                stored_pod_error((uint32_t)icon, &image, &h) == NULL) {
                run_pod((uint32_t)icon);
                show_home(true);
            }
        }
        if (os_time_ms() - last_scan >= RESCAN_MS) {
            last_scan = os_time_ms();
            show_home(false);
        }
        os_sleep_ms(TICK_MS);
    }
}

static void heartbeat(void *arg)
{
    (void)arg;
    for (;;) {
        port_heartbeat();
        os_sleep_ms(500);
    }
}

_Noreturn void kernel_start(void)
{
    os_task_create(&supervisor_task, "supervisor", supervisor, supervisor_stack,
                   sizeof supervisor_stack, PRIORITY_SUPERVISOR);
    os_task_create(&heartbeat_task, "heartbeat", heartbeat, heartbeat_stack,
                   sizeof heartbeat_stack, PRIORITY_HEARTBEAT);
    os_start();
}
