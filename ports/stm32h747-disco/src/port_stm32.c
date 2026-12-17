/* STM32H747 implementation of the driver interface and CPU hooks:
 * Pod sandbox (MPU), system call entry (SVC) and Pod faults. */
#include <stddef.h>

#include "board.h"
#include "kyron/kernel.h"
#include "kyron/kgate.h"
#include "kyron/pod.h"
#include "kyron/port.h"
#include "memmap.h"
#include "port_stm32.h"

/* An otherwise unused interrupt, raised to hand a Pod event to the kernel. */
#define POD_EVENT_IRQn SWPMI1_IRQn
#define POD_EVENT_PRIORITY 5

static const void *pod_tcb;
volatile uint32_t port_pod_running;

static struct {
    const char *fault; /* NULL for a system call */
    uint32_t number, a0, a1, *result;
    uint32_t address, pc;
} pending;

void port_log(const char *line)
{
    board_log("%s", line);
}

void port_heartbeat(void)
{
    HAL_GPIO_TogglePin(BOARD_LED_PORT, BOARD_LED_GREEN);
}

void port_pod_memory(uint8_t **base, uint32_t *size)
{
    *base = (uint8_t *)POD_SLOT_ADDR;
    *size = POD_SLOT_SIZE;
}

uint16_t port_pod_arch(void)
{
    return KPOD_ARCH_ARMV7EM;
}

uint32_t port_pod_store_count(void)
{
    return POD_STORE_COUNT;
}

uint8_t *port_pod_store(uint32_t index, uint32_t *size)
{
    *size = POD_STORE_SIZE;
    return (uint8_t *)(POD_STORE_ADDR + (index % POD_STORE_COUNT) * POD_STORE_SIZE);
}

void port_pod_task(const void *task)
{
    pod_tcb = task;
}

void port_on_task_switch(const void *task)
{
    port_pod_running = (pod_tcb != NULL && task == pod_tcb);
    __set_CONTROL(port_pod_running ? (__get_CONTROL() | 1U) : (__get_CONTROL() & ~1U));
    __ISB();
}

/* Unprivileged code may use the Pod slot and nothing else; privileged code keeps
 * the default memory map. The slot is executable, which SDRAM is not by default (POD-06). */
void port_sandbox_init(void)
{
    MPU_Region_InitTypeDef region = {0};

    HAL_MPU_Disable();
    region.Enable = MPU_REGION_ENABLE;
    region.Number = MPU_REGION_NUMBER0; /* all SDRAM: normal memory, privileged only */
    region.BaseAddress = SDRAM_ADDR;
    region.Size = MPU_REGION_SIZE_32MB;
    region.AccessPermission = MPU_REGION_PRIV_RW;
    region.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    region.TypeExtField = MPU_TEX_LEVEL1;
    region.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    region.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    region.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    HAL_MPU_ConfigRegion(&region);

    region.Number = MPU_REGION_NUMBER1; /* the Pod slot overrides it */
    region.BaseAddress = POD_SLOT_ADDR;
    region.Size = MPU_REGION_SIZE_4MB;
    region.AccessPermission = MPU_REGION_FULL_ACCESS;
    region.DisableExec = MPU_INSTRUCTION_ACCESS_ENABLE;
    region.TypeExtField = MPU_TEX_LEVEL1; /* normal memory, not cached */
    region.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    region.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    region.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    HAL_MPU_ConfigRegion(&region);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

    SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk | SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_USGFAULTENA_Msk;
    HAL_NVIC_SetPriority(POD_EVENT_IRQn, POD_EVENT_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(POD_EVENT_IRQn);
}

/* The interrupt is taken as soon as the current handler returns, before the Pod
 * can execute another instruction. */
static void raise_pod_event(void)
{
    NVIC_SetPendingIRQ(POD_EVENT_IRQn);
    __DSB();
    __ISB();
}

void SWPMI1_IRQHandler(void)
{
    if (pending.fault != NULL) {
        kernel_pod_fault_isr(pending.fault, pending.address, pending.pc);
    } else {
        kernel_pod_syscall_isr(pending.number, pending.a0, pending.a1, pending.result);
    }
}

__attribute__((used)) static void pod_svc(uint32_t *frame)
{
    uint32_t sp = (uint32_t)frame;

    pending.fault = "bad system call";
    pending.address = sp;
    pending.pc = 0;
    if (sp >= POD_SLOT_ADDR && sp <= POD_SLOT_ADDR + POD_SLOT_SIZE - 32U) {
        pending.pc = frame[6];
        if (pending.pc - 2U - POD_SLOT_ADDR < POD_SLOT_SIZE &&
            *(const uint8_t *)(pending.pc - 2U) == KG_SVC) {
            pending.fault = NULL;
            pending.a0 = frame[0];
            pending.a1 = frame[1];
            pending.number = frame[4]; /* r12 */
            pending.result = &frame[0];
        }
    }
    raise_pod_event();
}

/* SVC from the running Pod is a system call; otherwise FreeRTOS is starting. */
__attribute__((naked)) void SVC_Handler(void)
{
    __asm volatile(
        "tst lr, #4            \n"
        "beq 1f                \n"
        "ldr r0, =port_pod_running \n"
        "ldr r0, [r0]          \n"
        "cbz r0, 1f            \n"
        "mrs r0, psp           \n"
        "b pod_svc             \n"
        "1: b vPortSVCHandler  \n");
}

__attribute__((used)) static void fault(uint32_t exc_return, uint32_t *psp, const char *kind)
{
    uint32_t status = SCB->CFSR;
    uint32_t address = (status & SCB_CFSR_MMARVALID_Msk) ? SCB->MMFAR
                     : (status & SCB_CFSR_BFARVALID_Msk) ? SCB->BFAR : 0U;
    uint32_t sp = (uint32_t)psp;
    uint32_t pc = (sp >= POD_SLOT_ADDR && sp <= POD_SLOT_ADDR + POD_SLOT_SIZE - 32U) ? psp[6] : 0U;

    /* Only a fault raised by the Pod itself is survivable. */
    if (!port_pod_running || (exc_return & 8U) == 0) {
        board_log("KERNEL FAULT: %s CFSR=0x%08lX address=0x%08lX", kind,
                  (unsigned long)status, (unsigned long)address);
        board_panic();
    }
    SCB->CFSR = status;
    SCB->HFSR = SCB->HFSR;
    FPU->FPCCR &= ~FPU_FPCCR_LSPACT_Msk; /* drop the Pod's unsaved FPU registers */

    pending.fault = kind;
    pending.address = address;
    pending.pc = pc;
    raise_pod_event();
}

#define FAULT_HANDLER(name, kind)                                          \
    static const char name##_kind[] __attribute__((used)) = kind;          \
    __attribute__((naked)) void name(void)                                 \
    {                                                                      \
        __asm volatile("mov r0, lr \n mrs r1, psp \n ldr r2, =" #name "_kind \n b fault"); \
    }

FAULT_HANDLER(HardFault_Handler, "hard fault")
FAULT_HANDLER(MemManage_Handler, "memory access violation")
FAULT_HANDLER(BusFault_Handler, "bus fault")
FAULT_HANDLER(UsageFault_Handler, "illegal instruction")
