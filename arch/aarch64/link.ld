OUTPUT_ARCH(aarch64)
ENTRY(_start)
SECTIONS {
  . = 0x40080000;
  .text : { KEEP(*(.text.boot)) *(.text .text.*) }
  .rodata : { *(.rodata .rodata.*) }
  .data : { *(.data .data.*) }
  .bss (NOLOAD) : ALIGN(4096) {
    __bss_start = .;
    *(.bss .bss.* COMMON)
    . = ALIGN(16);
    __bss_end = .;
  }
  .arena (NOLOAD) : ALIGN(4096) {
    . += 65536;
    __stack_top = .;
    pool = .;
    . += 4M;
    pool_end = .;
  }
  __image_size = . - _start;
  /DISCARD/ : { *(.comment .note.* .eh_frame*) }
}
