/* trials.S — instructions that fail on purpose, on AArch64. Each has a name of its
 * own (fault_...), so that a test can compare its address with the report. */
	.text
	.globl check_brk, lab_brk
check_brk:			/* registers must keep their values */
	mov	x0, #0x1357
	mov	x12, #0x2468
	cmp	x0, x0
lab_brk:
	brk	#0x47
	b.ne	failed
	mov	x1, #0x2468
	cmp	x12, x1
	b.ne	failed
	ret
failed:	mov	x0, #0
	ret

	.globl write_word, fault_neighbour
write_word:
fault_neighbour:
	str	xzr, [x0]	/* planted: neighbour */
	ret

	.globl trial_null, fault_null
trial_null:
	mov	x0, #0x10
fault_null:
	str	xzr, [x0]	/* planted: null */

	.globl trial_constant, fault_constant
trial_constant:
	adrp	x0, readonly
	add	x0, x0, :lo12:readonly
fault_constant:
	str	xzr, [x0]	/* planted: constant */

	.globl trial_data
trial_data:
	adrp	x0, fault_data
	add	x0, x0, :lo12:fault_data
	br	x0		/* planted: data */

	.globl trial_undefined, fault_undefined
trial_undefined:
fault_undefined:
	udf	#0		/* planted: undefined */

/* what the compiler writes where it believes that nobody comes */
	.globl trial_otherbrk, fault_otherbrk
trial_otherbrk:
fault_otherbrk:
	brk	#1		/* planted: otherbrk */

	.globl trial_stack, fault_stack
trial_stack:
	ldr	x0, =0xffffffffbffefff0	/* in the page below the stack */
	mov	sp, x0
fault_stack:
	str	xzr, [sp]	/* planted: stack */

	.section .rodata, "a"
	.balign 8
	.globl readonly
readonly:
	.quad	7
	.data
	.balign 4
	.globl fault_data
fault_data:
	.long	0xd65f03c0	/* the instruction "ret" */
