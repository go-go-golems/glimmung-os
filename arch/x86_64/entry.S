/* entry.S — the first instructions of a kernel. RDI holds the address of the
 * boot record and is left alone, because C expects its first argument there. */
	.section .text.start, "ax"
	.globl start
start:
	cld
	xor	%ebp, %ebp	/* a debugger stops walking the stack here */
	call	kernel_main
1:	cli
	hlt
	jmp	1b
