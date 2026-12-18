/* STM32H747 implementation of the driver interface and CPU hooks:
 * Pod sandbox (MPU, execution from QSPI), system call entry (SVC) and Pod faults. */
#include <stddef.h>

#include "board.h"
#include "embrin/kernel.h"
#include "embrin/kgate.h"
#include "embrin/pod.h"
#include "embrin/port.h"
#include "memmap.h"
#include "mpu_cover.h"
#include "port_stm32.h"

/* An otherwise unused interrupt, raised to hand a Pod event to the kernel. */
#define POD_EVENT_IRQn SWPMI1_IRQn
#define POD_EVENT_PRIORITY 5

static const void *pod_tcb;
static bool flash_ok;
static uint32_t code_addr, code_size, ram_size; /* what the running Pod may touch */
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
    *base = (uint8_t *)POD_RAM_ADDR;
    *size = POD_RAM_SIZE;
}

void port_pod_frame(uint8_t **base, uint32_t *size)
{
    *base = (uint8_t *)POD_FRAME_ADDR;
    *size = POD_FRAME_SIZE;
}

void port_pod_big(uint8_t **base, uint32_t *size)
{
    *base = (uint8_t *)POD_BIG_ADDR;
    *size = POD_BIG_SIZE;
}

void port_staging(uint8_t **base, uint32_t *size)
{
    *base = (uint8_t *)STAGING_ADDR;
    *size = STAGING_SIZE;
}

uint16_t port_pod_arch(void)
{
    return KPOD_ARCH_ARMV7EM;
}

uint32_t port_pod_store_count(void)
{
    return flash_ok ? POD_PLACE_COUNT : 0U;
}

uint8_t *port_pod_store(uint32_t index, uint32_t *size)
{
    *size = (POD_PLACE_COUNT - index % POD_PLACE_COUNT) * POD_PLACE_SIZE;
    return (uint8_t *)(POD_STORE_ADDR + (index % POD_PLACE_COUNT) * POD_PLACE_SIZE);
}

const uint8_t *port_config(uint32_t copy, uint32_t *size)
{
    *size = POD_PLACE_SIZE;
    return flash_ok && copy < 2U ? (const uint8_t *)(CONFIG_ADDR + copy * POD_PLACE_SIZE) : NULL;
}

void port_set_flash(bool ok)
{
    flash_ok = ok;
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

static void region(uint32_t number, uint32_t base, uint8_t size, uint8_t access, bool execute,
                   bool cacheable, uint8_t disabled_eighths)
{
    MPU_Region_InitTypeDef r = {0};

    r.Enable = MPU_REGION_ENABLE;
    r.Number = (uint8_t)number;
    r.BaseAddress = base;
    r.Size = size;
    r.SubRegionDisable = disabled_eighths;
    r.AccessPermission = access;
    r.DisableExec = execute ? MPU_INSTRUCTION_ACCESS_ENABLE : MPU_INSTRUCTION_ACCESS_DISABLE;
    r.TypeExtField = cacheable ? MPU_TEX_LEVEL0 : MPU_TEX_LEVEL1;
    r.IsCacheable = cacheable ? MPU_ACCESS_CACHEABLE : MPU_ACCESS_NOT_CACHEABLE;
    r.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    r.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    HAL_MPU_ConfigRegion(&r);
}

/* The MPU_REGION_SIZE_* encoding of 2^(value+1) bytes, at least 32 KB. */
static uint8_t region_size(uint32_t bytes, uint32_t *actual)
{
    uint8_t code = MPU_REGION_SIZE_32KB;
    uint32_t size = 32U * 1024U;

    while (size < bytes && size < POD_RAM_SIZE) {
        size *= 2U;
        code++;
    }
    *actual = size;
    return code;
}

/* Regions 8 to 15 fence the Pod's blocks of flash. */
#define CODE_REGION MPU_REGION_NUMBER8
#define CODE_REGIONS 8U

/* Regions 8-15, 4 and 6 give the unprivileged Pod task its own flash, RAM and frame.
 * With no Pod, unprivileged code can access nothing. */
uint32_t port_pod_protect(const void *code, uint32_t bytes, uint32_t wanted_ram)
{
    HAL_MPU_Disable();
    for (uint32_t i = 0; i < CODE_REGIONS; i++) {
        HAL_MPU_DisableRegion(CODE_REGION + i);
    }
    if (code == NULL) {
        HAL_MPU_DisableRegion(MPU_REGION_NUMBER4);
        HAL_MPU_DisableRegion(MPU_REGION_NUMBER6);
        HAL_MPU_DisableRegion(MPU_REGION_NUMBER7);
        code_addr = code_size = ram_size = 0;
    } else {
        code_addr = (uint32_t)code;
        code_size = bytes;
        /* Exactly its own blocks: nothing before or after them. */
        mpu_piece_t pieces[CODE_REGIONS];
        const uint32_t count = mpu_cover((code_addr - POD_STORE_ADDR) / POD_PLACE_SIZE,
                                         kpod_span(bytes, POD_PLACE_SIZE) / POD_PLACE_SIZE,
                                         POD_PLACE_SIZE, pieces, CODE_REGIONS);
        for (uint32_t i = 0; i < count; i++) {
            uint8_t encoded = MPU_REGION_SIZE_128KB;
            for (uint32_t s = POD_PLACE_SIZE; s < pieces[i].size; s *= 2U) {
                encoded++;
            }
            region(CODE_REGION + i, POD_STORE_ADDR + pieces[i].offset, encoded,
                   MPU_REGION_PRIV_RO_URO, true, true, pieces[i].disabled);
        }
        /* Write-through cached, so the display hardware sees what was written. */
        region(MPU_REGION_NUMBER4, POD_RAM_ADDR, region_size(wanted_ram, &ram_size),
               MPU_REGION_FULL_ACCESS, false, true, 0U);
        region(MPU_REGION_NUMBER6, POD_FRAME_ADDR, MPU_REGION_SIZE_1MB, MPU_REGION_FULL_ACCESS,
               false, true, 0U);
    }
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
    SCB_CleanInvalidateDCache(); /* no line of one Pod is left for the next */
    SCB_InvalidateICache();
    return ram_size;
}

void port_pod_big_open(void)
{
    HAL_MPU_Disable();
    region(MPU_REGION_NUMBER7, POD_BIG_ADDR, MPU_REGION_SIZE_16MB, MPU_REGION_FULL_ACCESS, false,
           true, 0U);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

void port_flash_window(bool open)
{
    HAL_MPU_Disable();
    if (open) {
        region(MPU_REGION_NUMBER2, QSPI_ADDR, MPU_REGION_SIZE_128MB, MPU_REGION_PRIV_RO, false,
               true, 0U);
    } else {
        HAL_MPU_DisableRegion(MPU_REGION_NUMBER2); /* region 1 then forbids every access */
    }
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
    SCB_CleanInvalidateDCache();
    SCB_InvalidateICache();
}

/* Privileged code keeps the default map, with SDRAM and QSPI described as normal memory. */
void port_sandbox_init(void)
{
    HAL_MPU_Disable();
    /* Write-through, so the display and Chrom-ART always see what was drawn (GFX-06). */
    region(MPU_REGION_NUMBER0, SDRAM_ADDR, MPU_REGION_SIZE_32MB, MPU_REGION_PRIV_RW, false, true, 0U);
    /* Keep speculative reads off the QSPI window, then open the 128 MB that exist. */
    region(MPU_REGION_NUMBER1, QSPI_ADDR, MPU_REGION_SIZE_256MB, MPU_REGION_NO_ACCESS, false, false, 0U);
    region(MPU_REGION_NUMBER2, QSPI_ADDR, MPU_REGION_SIZE_128MB, MPU_REGION_PRIV_RO, false, true, 0U);
    /* Ethernet's descriptors, packet buffers and lwIP heap: DMA reads and writes them. */
    region(MPU_REGION_NUMBER3, ETH_RAM_ADDR, MPU_REGION_SIZE_64KB, MPU_REGION_PRIV_RW, false,
           false, 0U);
    region(MPU_REGION_NUMBER5, SENSOR_RAM_ADDR, MPU_REGION_SIZE_32KB, MPU_REGION_PRIV_RW, false,
           false, 0U); /* DMA writes here */
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
    SCB_EnableICache();
    SCB_EnableDCache();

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

/* A stacked exception frame must lie in the Pod's RAM before the kernel reads it. */
static bool in_pod_ram(uint32_t sp)
{
    return ram_size != 0 && sp >= POD_RAM_ADDR && sp <= POD_RAM_ADDR + ram_size - 32U;
}

__attribute__((used)) static void pod_svc(uint32_t *frame)
{
    uint32_t sp = (uint32_t)frame;

    pending.fault = "bad system call";
    pending.address = sp;
    pending.pc = 0;
    if (in_pod_ram(sp)) {
        pending.pc = frame[6];
        if (pending.pc - 2U - code_addr < code_size &&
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
    uint32_t pc = (in_pod_ram(sp)) ? psp[6] : 0U;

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
