.syntax unified
.cpu cortex-m4
.thumb

.extern main
.extern _estack
.extern _sidata
.extern _sdata
.extern _edata
.extern _sbss
.extern _ebss

.section .isr_vector,"a",%progbits
.align 7
.global __vector_table
__vector_table:
    .word _estack
    .word Reset_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word Default_Handler
    .word 0
    .word 0
    .word 0
    .word 0
    .word Default_Handler
    .word Default_Handler
    .word 0
    .word Default_Handler
    .word Default_Handler

.section .text.Reset_Handler,"ax",%progbits
.thumb_func
.global Reset_Handler
.type Reset_Handler, %function
Reset_Handler:
    ldr sp, =_estack

    /* Copy initialized data from its Flash load address into SRAM. */
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
.Lcopy_data:
    cmp r1, r2
    bcs .Lzero_bss_setup
    ldr r3, [r0], #4
    str r3, [r1], #4
    b .Lcopy_data

    /* C static-storage objects without an initializer must start as zero. */
.Lzero_bss_setup:
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
.Lzero_bss:
    cmp r1, r2
    bcs .Lc_runtime_ready
    str r3, [r1], #4
    b .Lzero_bss

.Lc_runtime_ready:
    bl main
1:
    wfi
    b 1b
.size Reset_Handler, .-Reset_Handler

.section .text.Default_Handler,"ax",%progbits
.thumb_func
.global Default_Handler
.type Default_Handler, %function
Default_Handler:
2:
    b 2b
.size Default_Handler, .-Default_Handler
