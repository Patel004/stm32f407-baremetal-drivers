/* STM32F407VG — 1 MB Flash, 112 KB SRAM1, 16 KB SRAM2, 64 KB CCM */

ENTRY(Reset_Handler)

_estack = ORIGIN(SRAM1) + LENGTH(SRAM1);   /* top of main stack */

_Min_Heap_Size  = 0x400;   /* 1 KB */
_Min_Stack_Size = 0x800;   /* 2 KB */

MEMORY
{
    FLASH  (rx)  : ORIGIN = 0x08000000, LENGTH = 1024K
    SRAM1  (rwx) : ORIGIN = 0x20000000, LENGTH = 112K
    SRAM2  (rwx) : ORIGIN = 0x2001C000, LENGTH = 16K
    CCM    (rw)  : ORIGIN = 0x10000000, LENGTH = 64K
}

SECTIONS
{
    /* ------------------------------------------------------------------ */
    /* Vector table must be first in Flash so the boot ROM can read SP/PC */
    /* ------------------------------------------------------------------ */
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
        . = ALIGN(4);
    } >FLASH

    /* ------------------------------------------------------------------ */
    /* Code and read-only data                                             */
    /* ------------------------------------------------------------------ */
    .text :
    {
        . = ALIGN(4);
        *(.text)
        *(.text*)
        *(.rodata)
        *(.rodata*)

        /* ARM exception unwind tables */
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
        _etext = .;
    } >FLASH

    .ARM.extab :
    {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } >FLASH

    .ARM :
    {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } >FLASH

    .preinit_array :
    {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } >FLASH

    .init_array :
    {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } >FLASH

    .fini_array :
    {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } >FLASH

    /* ------------------------------------------------------------------ */
    /* Initialized data: loaded from Flash, copied to SRAM at startup      */
    /* _sidata = load address (in Flash), _sdata/_edata = VMA (in SRAM)   */
    /* ------------------------------------------------------------------ */
    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data)
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } >SRAM1 AT>FLASH

    /* ------------------------------------------------------------------ */
    /* Zero-initialised data: no Flash storage needed                      */
    /* ------------------------------------------------------------------ */
    .bss :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } >SRAM1

    /* ------------------------------------------------------------------ */
    /* Heap grows up from _end; stack grows down from _estack              */
    /* Linker checks that both fit in the remaining SRAM.                  */
    /* ------------------------------------------------------------------ */
    ._user_heap_stack :
    {
        . = ALIGN(8);
        PROVIDE(end = .);
        PROVIDE(_end = .);
        . = . + _Min_Heap_Size;
        . = . + _Min_Stack_Size;
        . = ALIGN(8);
    } >SRAM1

    /* Discard C++ exception-handling sections we don't use */
    /DISCARD/ :
    {
        libc.a(*)
        libm.a(*)
        libgcc.a(*)
    }

    .ARM.attributes 0 :
    {
        *(.ARM.attributes)
    }
}
