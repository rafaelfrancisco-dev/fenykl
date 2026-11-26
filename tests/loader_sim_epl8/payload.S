/* Test payload for the PEN E-PL8 loader simulation, linked at LOAD + 0x1C (after the header):
   records that it ran, D0, D1, SP and CHCTR in check.c's `payload` (section .results at 0x7EAF0000)
   and returns. */
	.equ	REC, 0x7eaf0000

	.text
	.global	_start
_start:
	mov	d0,(REC+4)
	mov	d1,(REC+8)
	mov	sp,a0
	mov	a0,(REC+12)
	movhu	(0x8070),d0
	mov	d0,(REC+16)
	mov	1,d0
	mov	d0,(REC)
	rets
