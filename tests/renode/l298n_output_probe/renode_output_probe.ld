ENTRY(Reset_Handler)

MEMORY
{
    FLASH   (rx)  : ORIGIN = 0x08000000, LENGTH = 1024K
    MAILBOX (rw)  : ORIGIN = 0x20000000, LENGTH = 0x100
    RAM     (rwx) : ORIGIN = 0x20000100, LENGTH = 0x1FF00
}

_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
    /* Reserve the fixed SRAM mailbox separately from ordinary firmware RAM. */
    .mailbox (NOLOAD) :
    {
        __mailbox_start__ = .;
        . += LENGTH(MAILBOX);
        __mailbox_end__ = .;
    } > MAILBOX

    .text :
    {
        . = ALIGN(128);
        KEEP(*(.isr_vector))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH
    _sidata = LOADADDR(.data);

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    ASSERT(SIZEOF(.mailbox) == LENGTH(MAILBOX), "Renode mailbox reservation has unexpected size")
    ASSERT(_sdata >= ORIGIN(RAM), ".data overlaps the reserved Renode mailbox")
    ASSERT(_ebss <= ORIGIN(RAM) + LENGTH(RAM), ".bss exceeds the non-mailbox SRAM region")

    /DISCARD/ :
    {
        *(.comment*)
        *(.note*)
        *(.eh_frame*)
    }
}
