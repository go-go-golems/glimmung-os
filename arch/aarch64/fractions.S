/* fractions.S — the registers for fractions, 528 bytes (processor.h). The rest of
 * a kernel is compiled so that it never touches them. */
	.text
	.arch_extension simd
	.macro each what
	\what	q0, q1, [x0, #0]
	\what	q2, q3, [x0, #32]
	\what	q4, q5, [x0, #64]
	\what	q6, q7, [x0, #96]
	\what	q8, q9, [x0, #128]
	\what	q10, q11, [x0, #160]
	\what	q12, q13, [x0, #192]
	\what	q14, q15, [x0, #224]
	\what	q16, q17, [x0, #256]
	\what	q18, q19, [x0, #288]
	\what	q20, q21, [x0, #320]
	\what	q22, q23, [x0, #352]
	\what	q24, q25, [x0, #384]
	\what	q26, q27, [x0, #416]
	\what	q28, q29, [x0, #448]
	\what	q30, q31, [x0, #480]
	.endm

	.globl fractions_save, fractions_load
fractions_save:
	each	stp
	mrs	x1, fpsr
	mrs	x2, fpcr
	add	x0, x0, #512
	stp	x1, x2, [x0]
	ret
fractions_load:
	each	ldp
	add	x0, x0, #512
	ldp	x1, x2, [x0]
	msr	fpsr, x1
	msr	fpcr, x2
	ret
