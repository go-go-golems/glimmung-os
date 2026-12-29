/* guard.S — see guard.h. The registers that a function has to preserve are on
 * the stack, and guard_stack says where. After a fault that is all we need. */
	.text

	.globl guarded
guarded:
	push	%rbp
	mov	%rsp, %rbp
	push	%rbx
	push	%r12
	push	%r13
	push	%r14
	push	%r15
	sub	$8, %rsp	/* C wants a multiple of 16 before a call */
	mov	%rsp, guard_stack(%rip)
	call	*%rdi
	mov	$1, %eax
	jmp	leave

	.globl guard_failed
guard_failed:			/* RSP is what guard_stack said */
	xor	%eax, %eax
leave:
	movq	$0, guard_stack(%rip)
	add	$8, %rsp
	pop	%r15
	pop	%r14
	pop	%r13
	pop	%r12
	pop	%rbx
	pop	%rbp
	ret
