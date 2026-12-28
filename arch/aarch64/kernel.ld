/* The raw loader fixes both physical addresses. Before the high branch,
 * code and data use PC-relative addressing. ELF symbols name the high view. */
OUTPUT_ARCH(aarch64)
ENTRY(_start)
SECTIONS {
  __load = DEFINED(is_monitor) ? 0x4fe01000 : 0x40080000;
  . = DEFINED(is_monitor) ? 0xffffffffa0000000 : 0xffffffff80000000;
  .text : AT(__load) { KEEP(*(.text.boot)) *(.text .text.*) }
  ASSERT(_start == ADDR(.text), "the header of the file has to be its beginning")
  . = ALIGN(4096);
  __ro = .;
  .note.gnu.build-id : AT(__load + ADDR(.note.gnu.build-id) - _start) {
    build_id_note = .;
    KEEP(*(.note.gnu.build-id))
  }
  .rodata : AT(__load + ADDR(.rodata) - _start) {
    *(.rodata .rodata.*)
    /* Addresses of functions that a kernel may lack. They are those of the
     * high view, so the bootstrap must not use them: build.py checks that. */
    *(.got .got.*)
  }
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
    . += DEFINED(is_monitor) ? 0 : 65536;
    __stack1_top = .;
    . += 65536;
    __stack_top = .;
  }
  __image_size = . - _start;
  ASSERT(__image_size <= 0x180000, "bootstrap must fit the first RAM block")
  /DISCARD/ : { *(.comment .note.* .eh_frame*) }
}
