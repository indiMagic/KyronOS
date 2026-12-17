/* Start-up code for EmbrinOS in internal flash. The firmware is linked to run from RAM, so this
 * copies the image (included below) to AXI SRAM and starts it as a reset would. */
    .syntax unified
    .cpu cortex-m7
    .thumb

    .section .isr_vector, "a"
    .word 0x20020000          /* stack: end of DTCM */
    .word start
    .ascii "EMBRINBOOT"        /* lets flash.ps1 recognise its own area */
    .balign 1024

    .text
    .thumb_func
    .global start
start:
    ldr r0, =image
    ldr r1, =0x24000000
    ldr r2, =image_end
1:  ldmia r0!, {r3, r4}       /* whole 64-bit words, for the RAM's error correction */
    stmia r1!, {r3, r4}
    cmp r0, r2
    blo 1b
    dsb
    isb
    ldr r0, =0x24000000       /* the image begins with its vector table */
    ldr r1, =0xE000ED08       /* VTOR */
    str r0, [r1]
    ldr r1, [r0]
    msr msp, r1
    ldr r1, [r0, #4]
    bx r1
    .ltorg

    .section .image, "a"
    .balign 8
image:
    .incbin "embrinos.bin"
    .balign 8
image_end:
