/* Current EL uses SP_EL1. Each CPU reserves TPIDR_EL1 for its exception
 * stack top and TPIDRRO_EL0 for x0 on entry. No EL0 execution yet.
 * A nested exception cannot overwrite the outer frame. */
.section .text.vectors,"ax"
.balign 2048
.global vectors
vectors:
.macro slot number
    msr     tpidrro_el0, x0
    mrs     x0, tpidr_el1
    cbz     x0, nested
    msr     tpidr_el1, xzr
    sub     x0, x0, #304
    stp     x1, x2, [x0, #8]
    mov     x1, sp
    str     x1, [x0, #248]
    mov     sp, x0
    mrs     x1, tpidrro_el0
    str     x1, [sp]
    mov     x1, #\number
    str     x1, [sp, #288]
    b       save
    .balign 128
.endm
.irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    slot \n
.endr
nested:
    wfe
    b       nested
save:
    stp     x3, x4, [sp, #24]
    stp     x5, x6, [sp, #40]
    stp     x7, x8, [sp, #56]
    stp     x9, x10, [sp, #72]
    stp     x11, x12, [sp, #88]
    stp     x13, x14, [sp, #104]
    stp     x15, x16, [sp, #120]
    stp     x17, x18, [sp, #136]
    stp     x19, x20, [sp, #152]
    stp     x21, x22, [sp, #168]
    stp     x23, x24, [sp, #184]
    stp     x25, x26, [sp, #200]
    stp     x27, x28, [sp, #216]
    stp     x29, x30, [sp, #232]
    mrs     x1, elr_el1
    mrs     x2, spsr_el1
    stp     x1, x2, [sp, #256]
    mrs     x1, esr_el1
    mrs     x2, far_el1
    stp     x1, x2, [sp, #272]
    mov     x0, sp
    bl      exception
    ldp     x1, x2, [sp, #256]
    msr     elr_el1, x1
    msr     spsr_el1, x2
    ldp     x29, x30, [sp, #232]
    ldp     x27, x28, [sp, #216]
    ldp     x25, x26, [sp, #200]
    ldp     x23, x24, [sp, #184]
    ldp     x21, x22, [sp, #168]
    ldp     x19, x20, [sp, #152]
    ldp     x17, x18, [sp, #136]
    ldp     x15, x16, [sp, #120]
    ldp     x13, x14, [sp, #104]
    ldp     x11, x12, [sp, #88]
    ldp     x9, x10, [sp, #72]
    ldp     x7, x8, [sp, #56]
    ldp     x5, x6, [sp, #40]
    ldp     x3, x4, [sp, #24]
    mov     x0, sp
    ldr     x1, [x0, #248]
    mov     sp, x1
    add     x1, x0, #304
    msr     tpidr_el1, x1
    ldr     x2, [x0, #16]
    ldp     x0, x1, [x0]
    eret

/* Leave recognizable values live across a resumable exception. */
.text
.global check_brk, lab_brk
check_brk:
    mov     x0, #0x1357
    mov     x12, #0x2468
    cmp     x0, x0
lab_brk:
    brk     #0x47
    b.ne    failed
    mov     x1, #0x2468
    cmp     x12, x1
    b.ne    failed
    ret
failed:
    mov     x0, #0
    ret

.global write_word, fault_neighbour
write_word:
fault_neighbour:
    str     xzr, [x0]            // planted: neighbour
    ret

.global trial_null, fault_null
trial_null:
    mov     x0, #0x10
fault_null:
    str     xzr, [x0]            // planted: null

.global trial_constant, fault_constant
trial_constant:
    adr     x0, readonly
fault_constant:
    str     xzr, [x0]            // planted: constant

.global trial_data
trial_data:
    adr     x0, fault_data
    br      x0                   // planted: data

.global trial_undefined, fault_undefined
trial_undefined:
fault_undefined:
    udf     #0                   // planted: undefined

.global trial_otherbrk, fault_otherbrk
trial_otherbrk:
fault_otherbrk:
    brk     #0x47                // planted: otherbrk (different PC)

.global trial_stack, fault_stack
trial_stack:
    ldr     x0, =0xffffffffbffefff0
    mov     sp, x0
fault_stack:
    str     xzr, [sp]            // planted: stack

.section .rodata,"a"
.balign 8
.global readonly
readonly:
    .quad 7
.data
.balign 4
.global fault_data
fault_data:
    .long 0xd65f03c0             // ret, on a non-executable page
