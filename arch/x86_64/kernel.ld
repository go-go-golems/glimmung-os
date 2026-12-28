/* kernel.ld — where the parts of a kernel go. Each kind of content starts on a
 * page of its own, so that each can get its own rights: code may run and not
 * change, constants may do neither, data may change and not run. */
ENTRY(start)
PHDRS {
	text PT_LOAD FLAGS(5);
	rodata PT_LOAD FLAGS(4);
	data PT_LOAD FLAGS(6);
	note PT_NOTE FLAGS(4);
}
SECTIONS {
	. = 0xffffffff80000000;
	image_start = .;
	.text : { *(.text.start) *(.text .text.*) } :text
	. = ALIGN(4096);
	text_end = .;
	.rodata : { *(.rodata .rodata.*) } :rodata
	.note.gnu.build-id : {
		build_id_note = .;
		*(.note.gnu.build-id)
	} :rodata :note
	. = ALIGN(4096);
	rodata_end = .;
	.data : { *(.data .data.*) } :data
	.bss : { *(.bss .bss.*) *(COMMON) } :data
	. = ALIGN(4096);
	image_end = .;
	/DISCARD/ : { *(.comment) *(.eh_frame*) }
}
