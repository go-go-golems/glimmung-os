/* entry.S — the first instructions of the monitor. PSCI starts its processor here,
 * at the physical address of this code, with that of its boot record in x0. The
 * steps are those of boot/virt/entry.S. */
	.section .text.boot, "ax"
	.globl _start
_start:
	msr	daifset, #15
	mrs	x1, CurrentEL
	cmp	x1, #4
	b.ne	park
	msr	spsel, #1
	msr	tpidr_el1, xzr
	adr	x1, vectors
	msr	vbar_el1, x1
	isb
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
2:	bl	prepare_monitor
	cbz	x0, park
	mov	x20, x0
	adrp	x0, _start
	adrp	x1, __stack_top
	add	x1, x1, :lo12:__stack_top
	bl	forget_cached
	adrp	x0, low
	add	x0, x0, :lo12:low
	adrp	x1, tables
	add	x1, x1, :lo12:tables
	bl	use_tables
	ldr	x3, =high
	br	x3
high:
	ldr	x1, =0xffffffffb0000000	/* TOP in map.c */
	mov	sp, x1
	adr	x1, vectors
	msr	vbar_el1, x1
	mrs	x1, tcr_el1
	orr	x1, x1, #(1 << 7)
	msr	tcr_el1, x1
	isb
	msr	ttbr0_el1, xzr
	isb
	tlbi	vmalle1
	dsb	nsh
	isb
	adrp	x1, exception_stacks
	add	x1, x1, :lo12:exception_stacks
	add	x1, x1, #4, lsl #12
	msr	tpidr_el1, x1
	mov	x29, xzr
	mov	x30, xzr
	mov	x0, x20
	bl	monitor_main
park:	wfe
	b	park
