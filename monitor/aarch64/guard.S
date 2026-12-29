/* guard.S — see ../history/guard.h. The registers that a function has to preserve
 * are on the stack, and guard_stack says where. After a fault that is all we need. */
	.arch_extension fp
	.text

	.globl guarded
guarded:
	stp	x29, x30, [sp, #-160]!
	mov	x29, sp
	stp	x19, x20, [sp, #16]
	stp	x21, x22, [sp, #32]
	stp	x23, x24, [sp, #48]
	stp	x25, x26, [sp, #64]
	stp	x27, x28, [sp, #80]
	stp	d8, d9, [sp, #96]
	stp	d10, d11, [sp, #112]
	stp	d12, d13, [sp, #128]
	stp	d14, d15, [sp, #144]
	adrp	x1, guard_stack
	mov	x2, sp
	str	x2, [x1, :lo12:guard_stack]
	blr	x0
	mov	w0, #1
	b	leave

	.globl guard_failed
guard_failed:			/* SP is what guard_stack said */
	mov	w0, #0
leave:	adrp	x1, guard_stack
	str	xzr, [x1, :lo12:guard_stack]
	ldp	x19, x20, [sp, #16]
	ldp	x21, x22, [sp, #32]
	ldp	x23, x24, [sp, #48]
	ldp	x25, x26, [sp, #64]
	ldp	x27, x28, [sp, #80]
	ldp	d8, d9, [sp, #96]
	ldp	d10, d11, [sp, #112]
	ldp	d12, d13, [sp, #128]
	ldp	d14, d15, [sp, #144]
	ldp	x29, x30, [sp], #160
	ret
