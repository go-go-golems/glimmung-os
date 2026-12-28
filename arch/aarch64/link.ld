/* The Image is loaded at 0x40080000. Before the high branch, code and
 * data addresses must be PC-relative. ELF symbols name the high view. */
OUTPUT_ARCH(aarch64)
ENTRY(_start)
SECTIONS {
  __load = 0x40080000;
  . = 0xffffffff80000000;
  .text : AT(__load) { KEEP(*(.text.boot)) *(.text .text.*) }
  . = ALIGN(4096);
  __ro = .;
  .note.gnu.build-id : AT(__load + ADDR(.note.gnu.build-id) - _start) {
    build_id_note = .;
    KEEP(*(.note.gnu.build-id))
  }
  .rodata : AT(__load + ADDR(.rodata) - _start) { *(.rodata .rodata.*) }
  .got : { *(.got .got.*) }
  ASSERT(SIZEOF(.got) == 0, "bootstrap must use PC-relative addresses")
  . = ALIGN(4096);
  __rw = .;
  .data : AT(__load + ADDR(.data) - _start) { *(.data .data.*) }
  .bss (NOLOAD) : ALIGN(4096) {
    __bss_start = .;
    *(.bss .bss.* COMMON)
    . = ALIGN(4096);
    *(.handoff)
    . = ALIGN(4096);
    *(.tables)
    . = ALIGN(4096);
    __bss_end = .;
  }
  .stack (NOLOAD) : {
    __stack_bottom = .;
    . += 65536;
    __stack1_top = .;
    . += 65536;
    __stack_top = .;
  }
  __image_size = . - _start;
  ASSERT(__image_size <= 0x180000, "bootstrap must fit the first RAM block")
  /DISCARD/ : { *(.comment .note.* .eh_frame*) }
}
