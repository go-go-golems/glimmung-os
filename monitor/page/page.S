/* page.S — the files of the page, as they are, inside of the monitor. Each one
 * is followed by its end, so that routes.c knows how long it is. */
	.section .rodata

	.macro file name, path
	.globl	\name, \name\()_end
\name:	.incbin "\path"
\name\()_end:
	.endm

	file	page_html, "monitor/page/page.html"
	file	page_css, "monitor/page/page.css"
	file	page_js, "monitor/page/page.js"
	file	page_colors, "monitor/page/colors.css"

	.section .note.GNU-stack, "", @progbits
