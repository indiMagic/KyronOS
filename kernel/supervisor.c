/* Waits for a Pod in the Pod slot, runs it sandboxed and stops it when it ends,
 * faults or hangs (KRN-05). */
#include <stdio.h>
#include <string.h>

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
static uint64_t supervisor_stack[512], heartbeat_stack[128];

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

static void run_pod(uint8_t *slot, uint32_t slot_size)
{
    char name[KPOD_NAME_LEN];
    char line[128];
    kpod_header_t h;

    memcpy(&h, slot, sizeof h);
    memcpy(name, h.name, sizeof name);
    const kgate_pod_t pod = {name, slot, (uint32_t)(uintptr_t)slot, h.mem_size};
    (void)slot_size;

    snprintf(line, sizeof line, "Loading Pod '%s': %lu bytes, %lu bytes RAM", name,
             (unsigned long)h.image_size, (unsigned long)h.mem_size);
    port_log(line);

    os_signal_clear();
    port_pod_task(&pod_task);
    os_task_create(&pod_task, "pod", (void (*)(void *))(uintptr_t)h.entry,
                   slot + (h.mem_size - h.stack_size), h.stack_size, PRIORITY_POD);

    for (;;) {
        if (!os_signal_wait(WATCHDOG_MS)) {
            snprintf(line, sizeof line, "Pod '%s' stopped: no response for %u ms", name,
                     (unsigned)WATCHDOG_MS);
            port_log(line);
            break;
        }
        os_task_suspend(&pod_task);
        if (event.fault) {
            snprintf(line, sizeof line, "Pod '%s' stopped: %s at address 0x%08lX, pc 0x%08lX", name,
                     event.kind, (unsigned long)event.address, (unsigned long)event.pc);
            port_log(line);
            break;
        }
        uint32_t result;
        if (!kgate_call(&pod, event.number, event.a0, event.a1, &result)) {
            break;
        }
        *event.result = result;
        os_task_resume(&pod_task);
    }

    os_task_delete(&pod_task);
    port_pod_task(NULL);
}

static void supervisor(void *arg)
{
    (void)arg;
    uint8_t *slot;
    uint32_t slot_size;
    const char *last_error = NULL;

    port_pod_memory(&slot, &slot_size);
    memset(slot, 0, sizeof(kpod_header_t)); /* ignore anything left from before the reset */
    port_log("Kernel running; waiting for a Pod");

    for (;;) {
        uint32_t magic;
        memcpy(&magic, slot, sizeof magic);
        if (magic == KPOD_MAGIC) {
            os_sleep_ms(200); /* let the transfer finish */
            const char *error = kpod_check(slot, (uint32_t)(uintptr_t)slot, slot_size, port_pod_arch());
            if (error == NULL) {
                run_pod(slot, slot_size);
                memset(slot, 0, sizeof(kpod_header_t));
                port_log("Waiting for a Pod");
                last_error = NULL;
            } else if (error != last_error) {
                char line[96];
                snprintf(line, sizeof line, "Pod rejected: %s", error);
                port_log(line);
                last_error = error;
            }
        }
        os_sleep_ms(200);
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
