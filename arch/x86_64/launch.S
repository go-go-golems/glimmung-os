/* launch.S — the first instructions of another processor. launch.c copies them
 * to a page below 1 MiB. They do in 60 instructions what the firmware did for
 * the first processor: from 16 to 32 to 64 bits, in the order that the manual
 * prescribes (Intel SDM volume 3A, sections 12.9.1 and 12.8.5).
 *
 * Nobody knows at build time where the page will be. So the code finds its own
 * address and reads everything else from the values at the page's offset 0x100.
 * The offsets are those of struct values in launch.c. */
	.set VALUES, 0x100
	.set FAR_32, VALUES + 0
	.set FAR_64, VALUES + 8
	.set GDT_POINTER, VALUES + 16
	.set LOW_TABLES, VALUES + 24
	.set ARRIVED, VALUES + 28
	.set TABLES, VALUES + 32
	.set STACK, VALUES + 40
	.set ENTRY, VALUES + 48
	.set ARGUMENT, VALUES + 56

	.section .rodata.launch, "a"
	.globl launch_code, launch_32, launch_64, launch_code_end
	.code16
launch_code:
	cli
	cld
	mov	%cs, %ax	/* the page's address / 16 */
	mov	%ax, %ds	/* so data is counted from the page's start, too */
	movzwl	%ax, %ebx
	shl	$4, %ebx	/* EBX = the page's address, from here to the end */
	lgdtl	GDT_POINTER
	mov	$0x11, %eax	/* protected mode; all other bits off */
	mov	%eax, %cr0
	ljmpl	*FAR_32

	.code32
launch_32:
	mov	$0x10, %ax
	mov	%ax, %ds
	mov	%ax, %ss
	mov	$0x20, %eax	/* wide page table entries */
	mov	%eax, %cr4
	mov	LOW_TABLES(%ebx), %eax
	mov	%eax, %cr3
	mov	$0xc0000080, %ecx	/* EFER: long mode, MAP_NO_RUN allowed */
	xor	%edx, %edx
	mov	$0x900, %eax
	wrmsr
	mov	$0x80000011, %eax	/* page tables on, and with them long mode */
	mov	%eax, %cr0
	ljmpl	*FAR_64(%ebx)

	.code64
launch_64:
	mov	%ebx, %ebx	/* clears the upper half, which is undefined */
	mov	TABLES(%rbx), %rax
	mov	%rax, %cr3
	mov	STACK(%rbx), %rsp
	mov	ARGUMENT(%rbx), %rdi
	mov	ENTRY(%rbx), %rax
	movl	$1, ARRIVED(%rbx)	/* the page may be used for the next one */
	jmp	*%rax
launch_code_end:

	.text
	.globl	parked
parked:	cli
	hlt
	jmp	parked

	.section .rodata.launch, "a"
	.if launch_code_end - launch_code > VALUES
	.error "the code has grown into the values"
	.endif
