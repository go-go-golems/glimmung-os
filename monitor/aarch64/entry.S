/* PSCI enters this image at its load address. x0 is a physical record. */
.section .text.boot,"ax"
.global _start
_start:
    msr     daifset, #15
    mrs     x1, CurrentEL
    cmp     x1, #4
    b.ne    park
    msr     spsel, #1
    msr     tpidr_el1, xzr
    adr     x1, vectors
    msr     vbar_el1, x1
    isb
    adr     x1, __stack_top
    mov     sp, x1
    adr     x1, __bss_start
    adr     x2, __bss_end
1:  cmp     x1, x2
    b.hs    2f
    stp     xzr, xzr, [x1], #16
    b       1b
2:  bl      prepare_monitor
    cbz     x0, park
    mrs     x1, sctlr_el1
    ldr     x2, =0x81005
    orr     x1, x1, x2
    ldr     x3, =high
    msr     sctlr_el1, x1
    isb
    br      x3
high:
    ldr     x1, =0xffffffffb0000000
    mov     sp, x1
    adr     x1, vectors
    msr     vbar_el1, x1
    mrs     x1, tcr_el1
    orr     x1, x1, #(1 << 7)
    msr     tcr_el1, x1
    isb
    msr     ttbr0_el1, xzr
    isb
    tlbi    vmalle1
    dsb     sy
    isb
    adr     x1, emergency
    add     x1, x1, #16384
    msr     tpidr_el1, x1
    isb
    bl      monitor_main
park:
    wfe
    b       park
