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
2:  bl      start              // x0 is still QEMU's FDT pointer
park:
    wfe
    b       park

/* This one *function call* may clobber x0-x3. It is not a general handler. */
.global lab_brk
lab_brk:
    brk     #0x47
    ret

sync:
    mrs     x0, esr_el1
    lsr     w1, w0, #26
    cmp     w1, #0x3c
    b.ne    park
    uxth    w1, w0
    cmp     w1, #0x47
    b.ne    park
    mrs     x2, elr_el1
    adr     x3, lab_brk
    cmp     x2, x3
    b.ne    park
    add     x2, x2, #4
    msr     elr_el1, x2
    eret

.balign 2048
vectors:
    .rept 4
    b park
    .balign 128
    .endr
    b sync                      // synchronous, current EL, SP_EL1
    .balign 128
    .rept 11
    b park
    .balign 128
    .endr
