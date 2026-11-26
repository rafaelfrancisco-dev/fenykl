/* PEN E-PL8 FENYKL.BIN payload. The loader reads the file to 0xBD9B0010, the uncached alias of the
   0xFF padding 0x7D9B0010.. of the code the entry copies at reset; the payload runs and keeps its data
   there. The cached alias 0x7D951400..0x7EA49FFF is write-protected by the boot-time watch unit
   (loader.S, sdk/docs/epl8.md 3), so nothing may be linked at 0x7D9B.. . The first 0x1C bytes are the FNL2
   header added by `fenykl payload pack`, so the code starts at 0xBD9B002C. Everything including .bss
   must stay below the loader stub at 0xBD9B7E00 (32,240 bytes in all). The FENYKL task's stack is
   allocated by the kernel. ORIGIN and LENGTH follow load and
   max_size in target.toml (`fenykl payload pack` checks the result against them). */
ENTRY(_start)

MEMORY
{
	payload (rwx) : ORIGIN = 0xBD9B002C, LENGTH = 0x7DF0 - 0x1C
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
	/* FENYKL_SHARED data: whole 64-byte lines, used only through the uncached alias. In the file as
	   zeros: the loader copies them through the cached alias and writes the D-cache back before the
	   entry. */
	.shared : ALIGN(64) { *(.shared) . = ALIGN(64); } >payload
	.bss (NOLOAD) : ALIGN(4) {
		_fenykl_bss_start = .;	/* C: fenykl_bss_start (C symbols get a leading underscore) */
		*(.bss .bss.* COMMON)
		. = ALIGN(4);
		_fenykl_bss_end = .;
	} >payload
	/DISCARD/ : { *(.comment) *(.note .note.*) *(.eh_frame .eh_frame_hdr) }
}
