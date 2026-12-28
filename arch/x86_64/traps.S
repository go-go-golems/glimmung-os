/* traps.S — the 256 functions that the processor calls, 16 bytes each.
 *
 * For some numbers the processor puts an error code on the stack. For the
 * others we put a 0 there, so that struct trap always looks the same. */
	.text

	.globl trap_entries
	.p2align 4
trap_entries:
	.set number, 0
	.rept 256
	.p2align 4
	.set has_code, number == 8 || (number >= 10 && number <= 14)
	.if !(has_code || number == 17 || number == 21)
	push	$0
	.endif
	push	$number
	jmp	save_all
	.set number, number + 1
	.endr

save_all:
	push	%rax
	push	%rbx
	push	%rcx
	push	%rdx
	push	%rsi
	push	%rdi
	push	%rbp
	push	%r8
	push	%r9
	push	%r10
	push	%r11
	push	%r12
	push	%r13
	push	%r14
	push	%r15
	mov	%rsp, %rdi	/* struct trap * */
	cld
	testb	$3, 144(%rsp)	/* its cs: at which level was it? */
	jnz	1f
	call	trap
	jmp	go_on
	/* A program. Its registers are safe where they are, and nothing that is
	 * on the kernel's stack is needed any more (traps_save_to()). But three
	 * traps have stacks of their own, and there we go on: an NMI, a double
	 * fault and a machine check (traps.c). */
1:	mov	120(%rsp), %rax
	cmp	$2, %rax
	je	2f
	cmp	$8, %rax
	je	2f
	cmp	$18, %rax
	jne	3f
2:	call	trap
	jmp	go_on
3:	mov	176(%rdi), %rsp	/* behind struct trap */
	xor	%ebp, %ebp
	.weak	program_stopped
	call	program_stopped

	.globl	program_goes_on
program_goes_on:
	mov	%rdi, %rsp
go_on:
	pop	%r15
	pop	%r14
	pop	%r13
	pop	%r12
	pop	%r11
	pop	%r10
	pop	%r9
	pop	%r8
	pop	%rbp
	pop	%rdi
	pop	%rsi
	pop	%rdx
	pop	%rcx
	pop	%rbx
	pop	%rax
	add	$16, %rsp	/* the number and the error code */
	iretq
