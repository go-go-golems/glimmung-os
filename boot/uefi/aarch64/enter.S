/* enter.S — from the firmware's page tables to the kernel's. The architecture does
 * not allow to change the meaning of their entries (MAIR) and the size of addresses
 * (TCR) while they are in use. So they are switched off in between. The code goes
 * on at the same address then, because UEFI maps memory identically, and so do our
 * tables for the firmware. It uses no memory until it is in the kernel.
 *
 * enter_kernel(low root, high root, TCR, record, entry) */
	.text
	.globl enter_kernel, enter_end
	.balign 64
enter_kernel:
	msr	daifset, #15
	mrs	x5, sctlr_el1
	bic	x5, x5, #1		/* page tables */
	bic	x5, x5, #4		/* caches for data */
	dsb	sy
	msr	sctlr_el1, x5
	isb
	mov	x6, #0xff00		/* as in boot/virt/tables.S */
	msr	mair_el1, x6
	msr	tcr_el1, x2
	msr	ttbr0_el1, x0
	msr	ttbr1_el1, x1
	isb
	tlbi	vmalle1
	ic	iallu
	dsb	nsh
	isb
	movz	x6, #0x181d		/* SYSTEM_CONTROL_LOOSE of processor.h */
	movk	x6, #0x30d5, lsl #16
	msr	sctlr_el1, x6
	isb
	mov	x0, x3
	br	x4
enter_end:
