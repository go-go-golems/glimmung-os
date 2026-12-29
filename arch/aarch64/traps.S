/* traps.S — the 16 places to which the processor jumps, 128 bytes each. The
 * numbers in here are the places in struct trap (traps.h), which has 320 bytes.
 *
 * Places 0 to 7: the kernel itself was interrupted. Its stack may be what is
 * broken, so nothing is written there. TPIDR_EL1 has the end of a stack for this
 * case, and is 0 while that one is in use. TPIDRRO_EL0 holds x0 for a moment. A
 * program can read it, so it is erased again.
 *
 * Places 8 to 11: a program was interrupted. While it runs, SP_EL1 points to where
 * its registers belong (program_goes_on). */
	.section .text.vectors, "ax"

	.macro from_kernel number
	.balign 128
	msr	tpidrro_el0, x0
	mrs	x0, tpidr_el1
	tbz	x0, #63, nested		/* 0 or 1, and not an address of ours */
	msr	tpidr_el1, xzr
	sub	x0, x0, #320
	stp	x1, x2, [x0, #8]
	mov	x1, sp
	str	x1, [x0, #248]
	mov	sp, x0
	mrs	x1, tpidrro_el0
	msr	tpidrro_el0, xzr
	str	x1, [sp]
	mov	x1, #\number
	b	save_kernel
	.endm

	.macro from_program number
	.balign 128
	stp	x0, x1, [sp]
	mov	x1, #\number
	b	save_program
	.endm

	.balign 2048
	.globl vectors
vectors:
	.irp n, 0, 1, 2, 3, 4, 5, 6, 7
	from_kernel \n
	.endr
	.irp n, 8, 9, 10, 11
	from_program \n
	.endr
	.irp n, 12, 13, 14, 15		/* programs of 32 bits: there are none */
	.balign 128
	b	halt
	.endr
	.balign 128

	/* x3 to x30, the number in x1, and what the processor says */
	.macro save_rest
	str	x1, [sp, #288]
	stp	x3, x4, [sp, #24]
	stp	x5, x6, [sp, #40]
	stp	x7, x8, [sp, #56]
	stp	x9, x10, [sp, #72]
	stp	x11, x12, [sp, #88]
	stp	x13, x14, [sp, #104]
	stp	x15, x16, [sp, #120]
	stp	x17, x18, [sp, #136]
	stp	x19, x20, [sp, #152]
	stp	x21, x22, [sp, #168]
	stp	x23, x24, [sp, #184]
	stp	x25, x26, [sp, #200]
	stp	x27, x28, [sp, #216]
	stp	x29, x30, [sp, #232]
	mrs	x1, elr_el1
	mrs	x2, spsr_el1
	stp	x1, x2, [sp, #256]
	mrs	x1, esr_el1
	mrs	x2, far_el1
	stp	x1, x2, [sp, #272]
	.endm

	.macro load_rest
	ldp	x1, x2, [sp, #256]
	msr	elr_el1, x1
	msr	spsr_el1, x2
	ldp	x29, x30, [sp, #232]
	ldp	x27, x28, [sp, #216]
	ldp	x25, x26, [sp, #200]
	ldp	x23, x24, [sp, #184]
	ldp	x21, x22, [sp, #168]
	ldp	x19, x20, [sp, #152]
	ldp	x17, x18, [sp, #136]
	ldp	x15, x16, [sp, #120]
	ldp	x13, x14, [sp, #104]
	ldp	x11, x12, [sp, #88]
	ldp	x9, x10, [sp, #72]
	ldp	x7, x8, [sp, #56]
	ldp	x5, x6, [sp, #40]
	ldp	x3, x4, [sp, #24]
	.endm

save_kernel:
	save_rest
	mov	x0, sp
	bl	kernel_interrupted
	load_rest
	mov	x0, sp
	ldr	x1, [x0, #248]
	mov	sp, x1
	add	x1, x0, #320
	msr	tpidr_el1, x1
	ldr	x2, [x0, #16]
	ldp	x0, x1, [x0]
	eret

save_program:
	str	x2, [sp, #16]
	save_rest
	mrs	x1, sp_el0
	str	x1, [sp, #248]
	mov	x0, sp
	ldr	x1, [sp, #320]		/* behind struct trap: traps_save_to() */
	mov	sp, x1
	mov	x29, xzr
	mov	x30, xzr
	bl	program_interrupted

	/* a fault while another one was being reported */
nested:
	cbnz	x0, halt		/* and one more */
	mov	x0, #1
	msr	tpidr_el1, x0
	adrp	x0, last_stack
	add	x0, x0, :lo12:last_stack
	add	sp, x0, #4096
	mrs	x0, elr_el1
	mrs	x1, esr_el1
	mrs	x2, far_el1
	bl	nested_fault
halt:	wfe
	b	halt

	.text
	.globl program_goes_on
program_goes_on:
	msr	daifset, #1		/* no FIQ until ERET: it would change ELR */
	mov	sp, x0
	dsb	ishst			/* its page tables are complete */
	ldr	x1, [sp, #248]
	msr	sp_el0, x1
	load_rest
	ldr	x2, [sp, #16]
	ldp	x0, x1, [sp]
	eret
