/* PEN E-PL8 big-region FENYKL payload (target epl8x). sdk/projects/xboot reads C:\FENYKLX.BIN to
   0xBE692000, the uncached alias of the sec4 -> sec5 gap 0x7E692000..0x7E700000 of the main code,
   checks it and calls its entry; the payload runs and keeps its data there. The cached alias is in
   the watch unit's no-write range 0x7D951400..0x7EA49FFF, so nothing is linked at 0x7E69.. . The first
   0x1C bytes are the FNL2 header, so the code starts at 0xBE69201C. Everything including .bss stays
   below sec5 (0xBE700000). ORIGIN and LENGTH follow load and max_size in target.toml. */
ENTRY(_start)

MEMORY
{
	payload (rwx) : ORIGIN = 0xBE69201C, LENGTH = 0x6E000 - 0x1C
}

SECTIONS
{
	.text : { KEEP(*(.text.start)) *(.text .text.*) } >payload
	.rodata : { *(.rodata .rodata.*) } >payload
	/* Option descriptors of sdk/lib/cfg.c (sdk/docs/config.md), iterated as one array. */
	.fenykl_cfg : ALIGN(4) {
		_fenykl_cfg_start = .;
		KEEP(*(.fenykl_cfg))
		_fenykl_cfg_end = .;
	} >payload
	.data : { *(.data .data.*) . = ALIGN(4); } >payload
	/* FENYKL_SHARED data: whole 64-byte lines, used only through the uncached alias. */
	.shared : ALIGN(64) { *(.shared) . = ALIGN(64); } >payload
	.bss (NOLOAD) : ALIGN(4) {
		_fenykl_bss_start = .;
		*(.bss .bss.* COMMON)
		. = ALIGN(4);
		_fenykl_bss_end = .;
	} >payload
	/DISCARD/ : { *(.comment) *(.note .note.*) *(.eh_frame .eh_frame_hdr) }
}
