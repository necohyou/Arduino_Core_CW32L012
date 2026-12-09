/*
  CW32L012x8_FLASH.ld — linker script for CW32L012x8 (LLD / Arm Clang)
  FLASH: 64 KB @ 0x0000_0000   RAM: 8 KB @ 0x2000_0000
*/

ENTRY(Reset_Handler)

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 0xFE00  /* 63.5K: page 127 is the EEPROM */
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 8K
}

_estack        = ORIGIN(RAM) + LENGTH(RAM);
_Min_Heap_Size  = 0x200;   /* 512 bytes heap  */
_Min_Stack_Size = 0x400;   /* 1 KB stack      */

SECTIONS
{
  .isr_vector :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector))
    . = ALIGN(4);
  } > FLASH

  .text :
  {
    . = ALIGN(4);
    *(.text)
    *(.text*)
    KEEP(*(.init))
    KEEP(*(.fini))
    . = ALIGN(4);
    _etext = .;
  } > FLASH

  .rodata :
  {
    . = ALIGN(4);
    *(.rodata)
    *(.rodata*)
    . = ALIGN(4);
  } > FLASH

  .ARM.extab :
  {
    *(.ARM.extab* .gnu.linkonce.armextab.*)
  } > FLASH

  .ARM.exidx :
  {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } > FLASH

  .preinit_array :
  {
    PROVIDE(__preinit_array_start = .);
    KEEP(*(.preinit_array*))
    PROVIDE(__preinit_array_end = .);
  } > FLASH

  .init_array :
  {
    PROVIDE(__init_array_start = .);
    PROVIDE(__bothinit_array_start = .);
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array*))
    PROVIDE(__init_array_end = .);
    PROVIDE(__bothinit_array_end = .);
  } > FLASH

  .fini_array :
  {
    PROVIDE_HIDDEN(__fini_array_start = .);
    KEEP(*(SORT(.fini_array.*)))
    KEEP(*(.fini_array*))
    PROVIDE_HIDDEN(__fini_array_end = .);
  } > FLASH

  _sidata = LOADADDR(.data);

  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data)
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > RAM AT> FLASH

  .bss :
  {
    . = ALIGN(4);
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss)
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } > RAM

  . = ALIGN(8);
  _end = .;
  PROVIDE(end = .);

  /* picolibc sbrk() (weak, in libc.a) serves malloc()/String from here.
     The heap may grow up to _estack - _Min_Stack_Size, so malloc() can
     never eat the stack reserve. */
  __heap_start = .;
  __heap_end   = _estack - _Min_Stack_Size;

  /* Heap / stack sanity check.  Done with ASSERT rather than a filled
     "._user_heap_stack" section: that section would be reported as 1.5 KB of
     used RAM by --print-memory-usage in every sketch, even in Blink. */
  /* Written as an addition on purpose: the linker compares unsigned values, so
     "__heap_end - __heap_start >= _Min_Heap_Size" would pass when the heap
     start already lies above __heap_end (difference wraps to a huge number). */
  ASSERT(__heap_start + _Min_Heap_Size <= __heap_end,
         "RAM overflowed: not enough room for _Min_Heap_Size (512 B) of heap besides the _Min_Stack_Size (1 KB) reserved for the stack")

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
