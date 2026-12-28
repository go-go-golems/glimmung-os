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
	call	trap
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
