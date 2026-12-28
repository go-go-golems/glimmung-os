/* tables.S — switch the page tables and the caches on. Both kernels do it, each
 * with its own tables. */
	.text

/* use_tables(low, high): the physical addresses of both roots. It returns to where
 * it came from, so low has to show this code where it is. It writes nothing to
 * memory. The control registers get the values of processor.c. Low addresses have
 * 39 bits here, so one table less is needed. */
	.globl use_tables
use_tables:
	mov	x2, #0xff00		/* 0: a device, 1: memory with caches */
	ldr	x3, =0xb5103519
	dsb	sy
	msr	mair_el1, x2
	msr	tcr_el1, x3
	msr	ttbr0_el1, x0
	msr	ttbr1_el1, x1
	isb
	tlbi	vmalle1
	ic	iallu
	dsb	nsh
	isb
	ldr	x2, =0x30dd181d		/* SYSTEM_CONTROL of processor.h */
	msr	sctlr_el1, x2
	isb
	ret

/* forget_cached(from, to): the caches drop what they have for these addresses,
 * without writing it to memory. */
	.globl forget_cached
forget_cached:
	mrs	x2, ctr_el0
	ubfx	x2, x2, #16, #4
	mov	x3, #4
	lsl	x3, x3, x2		/* the bytes of a line */
	sub	x4, x3, #1
	bic	x0, x0, x4
1:	dc	ivac, x0
	add	x0, x0, x3
	cmp	x0, x1
	b.lo	1b
	dsb	sy
	ret
