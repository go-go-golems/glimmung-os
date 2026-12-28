/* QEMU virt, raw arm64 Image, 4 KiB granule, little endian. No EFI stub. */
.section .text.boot,"ax"
.global _start
_start:
    b       enter
    .long   0
    .quad   0x80000
    .quad   __image_size
    .quad   2
    .quad   0,0,0
    .long   0x644d5241
    .long   0
enter:
    msr     daifset, #15
    mrs     x1, CurrentEL
    cmp     x1, #4
    b.ne    park
    msr     spsel, #1
    msr     tpidr_el1, xzr
    adrp    x1, __stack_top
    add     x1, x1, :lo12:__stack_top
    mov     sp, x1
    adr     x1, vectors
    msr     vbar_el1, x1
    isb
    adrp    x1, __bss_start
    add     x1, x1, :lo12:__bss_start
    adrp    x2, __bss_end
    add     x2, x2, :lo12:__bss_end
1:  cmp     x1, x2
    b.hs    2f
    stp     xzr, xzr, [x1], #16
    b       1b
2:  bl      prepare            // x0 = FDT, returns physical boot record
    mov     x19, #0
    b       enable

// PSCI CPU_ON passes the slot in x0. BSS and both trees are already live.
.global secondary_entry
secondary_entry:
    msr     daifset, #15
    cmp     x0, #1
    b.ne    park
    mrs     x1, CurrentEL
    cmp     x1, #4
    b.ne    park
    msr     spsel, #1
    msr     tpidr_el1, xzr
    mov     x19, #1
    adrp    x1, __stack1_top
    add     x1, x1, :lo12:__stack1_top
    mov     sp, x1
    adr     x1, vectors
    msr     vbar_el1, x1
    isb
    bl      use_tables
enable:
    // The initial low RX block is only for this jump. No stack accesses.
    mrs     x1, sctlr_el1
    ldr     x2, =0x81005        // WXN, I, C, M
    orr     x1, x1, x2
    ldr     x3, =high
    msr     sctlr_el1, x1
    isb
    br      x3
high:
    ldr     x1, =0xffffffffc0000000
    cbz     x19, 3f
    sub     x1, x1, #17, lsl #12    // sixteen pages plus one guard
3:
    mov     sp, x1
    adr     x1, vectors
    msr     vbar_el1, x1
    mrs     x1, tcr_el1
    orr     x1, x1, #(1 << 7)   // EPD0
    msr     tcr_el1, x1
    isb
    msr     ttbr0_el1, xzr
    isb
    tlbi    vmalle1
    dsb     sy
    isb
    adrp    x1, exception_stacks
    add     x1, x1, :lo12:exception_stacks
    add     x1, x1, #16384
    add     x1, x1, x19, lsl #14
    msr     tpidr_el1, x1
    isb
    cbnz    x19, secondary_main
    bl      kernel_main         // x0 is still the physical record
park:
    wfe
    b       park
