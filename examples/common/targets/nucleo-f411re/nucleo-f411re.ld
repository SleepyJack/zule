/* Memory layout of the NUCLEO-F411RE's STM32F411RE: 512 KiB of flash, where the
 * vector table sits at the start, and 128 KiB of SRAM for data, the C library's
 * heap, and the stack. The heap starts at `end`, where the C library's sbrk()
 * expects it, and grows up towards the stack, which starts at the top of SRAM. */
MEMORY
{
    FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 512K
    RAM (rwx)  : ORIGIN = 0x20000000, LENGTH = 128K
}

ENTRY(Reset_Handler)

SECTIONS
{
    .text :
    {
        KEEP(*(.vectors))
        *(.text*)
        *(.rodata*)
        *(.ARM.exidx*)
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
        __preinit_array_start = .;
        KEEP(*(.preinit_array))
        __preinit_array_end = .;
        __init_array_start = .;
        KEEP(*(.init_array*))
        __init_array_end = .;
        __fini_array_start = .;
        KEEP(*(.fini_array*))
        __fini_array_end = .;
    } > FLASH

    .data :
    {
        board_data_start = .;
        *(.data*)
        board_data_end = .;
    } > RAM AT > FLASH
    board_data_load = LOADADDR(.data);

    .bss (NOLOAD) :
    {
        board_bss_start = .;
        *(.bss*)
        *(COMMON)
        board_bss_end = .;
    } > RAM

    . = ALIGN(8);
    end = .;

    board_stack_top = ORIGIN(RAM) + LENGTH(RAM);
}
