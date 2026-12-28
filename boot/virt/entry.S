/* entry.S — the first instructions on QEMU's machine "virt". The file begins with
 * the header of a Linux kernel for Arm (Documentation/arch/arm64/booting.rst),
 * because QEMU loads those and passes the device tree. There is no firmware.
 *
 * Until "high" the processor uses physical addresses, and no caches for data. */
	.section .text.boot, "ax"
	.globl _start
_start:
	b	enter
	.long	0
	.quad	0x80000			/* from the start of memory */
	.quad	__image_size
	.quad	2			/* pages of 4096 bytes */
	.quad	0, 0, 0
	.long	0x644d5241		/* "ARM\x64" */
	.long	0

	/* What each processor does first: no interrupts, our stack pointer and our
	 * traps. At another level than 1 it stops. */
	.macro begin
	msr	daifset, #15
	mrs	x1, CurrentEL
	cmp	x1, #4
	b.ne	park
	msr	spsel, #1
	msr	tpidr_el1, xzr
	adr	x1, vectors
	msr	vbar_el1, x1
	isb
	.endm

enter:
	begin
	adrp	x1, __stack_top
	add	x1, x1, :lo12:__stack_top
	mov	sp, x1
	adrp	x1, __bss_start
	add	x1, x1, :lo12:__bss_start
	adrp	x2, __bss_end
	add	x2, x2, :lo12:__bss_end
1:	cmp	x1, x2
	b.hs	2f
	stp	xzr, xzr, [x1], #16
	b	1b
2:	bl	prepare			/* the tree in x0; the boot record comes back */
	mov	x20, x0
	/* Everything so far went to memory, past the caches. If they have something
	 * older for these addresses, it must go before they are switched on. */
	adrp	x0, _start
	adrp	x1, __stack_top
	add	x1, x1, :lo12:__stack_top
	bl	forget_cached
	mov	x19, #0
	b	enable

/* PSCI starts another processor here, with its number in x0. It needs no stack
 * until it has page tables. */
	.globl secondary_entry
secondary_entry:
	begin
	mov	x19, x0
enable:
	adrp	x0, low
	add	x0, x0, :lo12:low
	adrp	x1, tables
	add	x1, x1, :lo12:tables
	bl	use_tables
	ldr	x3, =high
	br	x3
high:					/* from here on at IMAGE_BASE */
	adr	x1, vectors
	msr	vbar_el1, x1
	mrs	x1, tcr_el1
	orr	x1, x1, #(1 << 7)	/* no low addresses any more */
	msr	tcr_el1, x1
	isb
	msr	ttbr0_el1, xzr
	isb
	tlbi	vmalle1
	dsb	nsh
	isb
	adrp	x1, exception_stacks
	add	x1, x1, :lo12:exception_stacks
	add	x1, x1, #4, lsl #12	/* the end of the first one */
	add	x1, x1, x19, lsl #14
	msr	tpidr_el1, x1
	mov	x29, xzr
	mov	x30, xzr
	cbnz	x19, 1f
	ldr	x1, =0xffffffffc0000000	/* STACK_TOP */
	mov	sp, x1
	mov	x0, x20
	bl	kernel_main
	b	park
1:	adrp	x1, the_order		/* see launch.c */
	add	x1, x1, :lo12:the_order
	ldp	x2, x3, [x1]
	mov	sp, x2
	mov	x0, x19
	mov	x4, #1
	add	x1, x1, #16
	stlr	x4, [x1]		/* the_order may be used for the next one */
	blr	x3
park:	wfe
	b	park
