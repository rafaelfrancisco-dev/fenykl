/* Simulator layout for the PEN E-PL8 loader stub test: the pinned hook and stub bytes at their run
   addresses, the harness above sec7 (0x7E996800.. on the camera, unused here). The .fw.<name> jumps
   to the mocks are placed by the test with --section-start at the addresses of loader.ld. */
ENTRY(_sim_start)

_usr3_tail = 0x7dacb7f8;

SECTIONS
{
	.hook 0x7dacb7f8 : { KEEP(*(.hook)) }
	.stub 0x7d9b7e00 : { KEEP(*(.stub)) }
	.text 0x7ea00000 : {
		*(.text .text.*) *(.rodata .rodata.*) *(.data .data.*) *(.bss .bss.* COMMON)
	}
	/* written by the test payload at fixed addresses (payload.S) */
	.results 0x7eaf0000 : { KEEP(*(.results)) }
}
