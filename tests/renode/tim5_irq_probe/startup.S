.syntax unified
.cpu cortex-m4
.thumb
.global g_pfnVectors
.global Reset_Handler
.extern main
.extern TIM5_IRQHandler
.extern Default_Handler
.extern _estack
.extern _sidata
.extern _sdata
.extern _edata
.extern _sbss
.extern _ebss
.section .isr_vector,"a",%progbits
.align 8
g_pfnVectors:
 .word _estack
 .word Reset_Handler
 .rept 14
 .word Default_Handler
 .endr
 .rept 50
 .word Default_Handler
 .endr
 .word TIM5_IRQHandler
.text
.thumb_func
Default_Handler:
 b .
.thumb_func
Reset_Handler:
 ldr sp, =_estack
 ldr r0, =_sidata
 ldr r1, =_sdata
 ldr r2, =_edata
1:
 cmp r1, r2
 bcs 2f
 ldr r3, [r0], #4
 str r3, [r1], #4
 b 1b
2:
 ldr r1, =_sbss
 ldr r2, =_ebss
 movs r3, #0
3:
 cmp r1, r2
 bcs 4f
 str r3, [r1], #4
 b 3b
4:
 bl main
5:
 wfi
 b 5b
