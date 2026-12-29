/* start.S — the first instructions of the nucleus after a loader, already at its
 * own addresses. x0 has the physical address of the boot record. Another processor
 * begins at launch_start, at a physical address and without page tables. */
	.section .text.start, "ax"
	.globl start
start:
	msr	daifset, #15
	msr	spsel, #1
	mov	x19, #0
	mov	x20, x0
	ldr	x1, =0xffffffffc0000000	/* STACK_TOP */
	mov	sp, x1
	bl	ready
	mov	x0, x20
	bl	start_with_board	/* launch.c */
1:	wfe
	b	1b

/* The traps and their stack, for processor x19. Low addresses go off. */
ready:
	adrp	x1, vectors
	add	x1, x1, :lo12:vectors
	msr	vbar_el1, x1
	adrp	x1, exception_stacks
	add	x1, x1, :lo12:exception_stacks
	add	x1, x1, #4, lsl #12
	add	x1, x1, x19, lsl #14
	msr	tpidr_el1, x1
	mrs	x1, tcr_el1
	orr	x1, x1, #(1 << 7)
	msr	tcr_el1, x1
	isb
	msr	ttbr0_el1, xzr
	isb
	tlbi	vmalle1
	dsb	nsh
	isb
	mov	x2, x30
	mov	x29, xzr
	mov	x30, xzr
	br	x2

/* x0: the physical address of struct order in launch.c. Its numbers are read past
 * the caches, so launch.c has sent them to memory. */
	.balign 64
	.globl launch_start
launch_start:
	msr	daifset, #15
	mrs	x1, CurrentEL
	cmp	x1, #4
	b.ne	1b
	msr	spsel, #1
	ldp	x1, x2, [x0]		/* low and high root */
	ldp	x3, x4, [x0, #16]	/* TCR, stack */
	ldp	x5, x19, [x0, #32]	/* function, number */
	mov	x6, #0xff00
	dsb	sy
	msr	mair_el1, x6
	msr	tcr_el1, x3
	msr	ttbr0_el1, x1
	msr	ttbr1_el1, x2
	isb
	tlbi	vmalle1
	ic	iallu
	dsb	nsh
	isb
	movz	x6, #0x181d
	movk	x6, #0x30d5, lsl #16
	msr	sctlr_el1, x6
	isb
	mov	x2, #1
	add	x1, x0, #48
	stlr	x2, [x1]		/* the_order may be used for the next one */
	mov	sp, x4
	ldr	x2, [x0, #56]
	cbz	x2, own
	mov	x0, x19			/* another kernel: its own first instruction */
	br	x5
own:	ldr	x6, =high
	br	x6
high:	mov	x21, x5
	bl	ready
	mov	x0, x19
	blr	x21
2:	wfe
	b	2b
