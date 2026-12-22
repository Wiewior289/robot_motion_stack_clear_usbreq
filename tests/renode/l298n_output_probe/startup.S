.syntax unified
.cpu cortex-m4
.thumb

.global Reset_Handler
.type Reset_Handler, %function
.extern main
.extern _estack

Reset_Handler:
    ldr sp, =_estack
    bl main
1:
    wfi
    b 1b
.size Reset_Handler, .-Reset_Handler
