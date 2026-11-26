/* PEN E-PL8 v1.1 FENYKL.BIN boot loader, ported from sdk/arch/em10ii/loader/loader.S.
   The bytes flashed are pinned in patch.toml; tests/test_fenykl_loader.py checks that this source
   still assembles to them. All addresses are main-code-01 run addresses (block 0 at 0x7D971020);
   the evidence for each one is in firmware.toml and the notes below.

   .hook replaces the final `call task_self_end,[],8` of the startup task Usr3 (USRSTART_THIRD,
   entry 0x7DACAFFD, section 1) at 0x7DACB7F8, after Usr3 has started USTART4. Usr3 is started only
   by Usr1 (0x7DACAE86) and Usr1 only by Usr0 (0x7D991C5E) or by the SD update client's no-file
   fallback (FIRMUP_CLI 0x7DE32422 -> 0x7DB040D8). An update boot that finds DCOLYMP\E126????.BIN
   never starts USTART1 (it ends in 0x7DB041E7's `bra 0x7DB0425A`), so it never runs the loader.

   fenykl_spawn (.text, padding 0x7D9B0010..0x7D9B8000 of the code the entry copies from flash at
   reset, unreferenced) returns to the stock behaviour at once unless the power-on factor (u32
   0x606ED210, the wake source's key code, written by 0x7DABBF8E) is 12, key 0xC "Powr" in the key
   name table 0x7DB10000..: a power-button boot. Every other factor is refused: 0x400 (UsbC, the USB
   cable), 0x1506 (MdaC, card door), 0x1000001 (no wake bit), 0x1901, 0x2000000 and the rest. The
   E-PL8 has a power button, not a lever: there is no relay boot to accept.
   It then waits until section_wait has run for sections 1..4 (bits 0..3 of the loaded mask
   0xA0AB24D8, set by the waiter 0x7D991DEB in Usr0 (1, 2), Usr3 (3) and Usr4 (4)). Section 5's bit
   is not waited for: Usr4 requests section 5 without waiting and Usr5's request for section 7
   replaces the pending number, so bit 4 may never be set. Only then it starts the FENYKL task with
   stack base 0: the kernel allocates the 16 KiB stack from its pool (0x7D980CDE -> 0x7D986C44), as
   for the firmware's own caller 0x7DC29AB3. The hook never waits for the card.

   Memory (tested on the body, sdk/docs/epl8.md 3): the boot code (0x7D9D0983) programs
   the watch unit 0x99700000 from the table 0x7DA50D68 with two groups of four ranges. Group 1
   (0x7DA50D68): 0..0x7FFF, 0xA000..0x1FFFFFFF, 0x38000000..0x3FFFFFFF, 0x47002000..0x5FFFFFFF, no
   access. Group 2 (0x7DA50D88): the same plus flash ..0x46FFFFFF and the code 0x7D951400..0x7EA49FFF,
   which must stay readable: no write. Every write through the cached alias of the code range
   restarted the camera: a stack at 0x7E6FC000, a file read to 0x7E692000 or to 0x7D9B0010. The boot
   code writes code through the uncached alias (0x7D980000 as 0xBD980000, 0x7D9711DA), which no range
   names. So the payload lives in the 0xFF padding 0x7D9B0010..0x7D9B8000 of the reset-copied code,
   used ONLY through its uncached alias: LOAD 0xBD9B0010..0xBD9B7E00 is read, checked, linked and run
   there (code, data and .bss), never written through 0x7D9B..; the stub sits above it at
   0x7D9B7E00..0x7D9B8000 (cached, flashed, never written). The 16 zero bytes 0x7D9B0000..0x7D9B0010
   are left alone.

   The task waits until the card is ready: fat_mounted[0] (u16 0xA0AF1528) == 1 and bit 0 of the
   DCF-mount word (u16 0xA0AF1004) clear, the two words fileif_get_media_status(0) turns into its
   0x100 and 0x4000 bits (0x7DE705BE, 0x7DE6A33B). The function itself is not called: it was the
   first suspect for the restarts and reading the words is enough. It then reads ui_key_get_state(0x400)
   (UsbC; 1 = no cable). With a cable (or any other value) the card may belong to a PC: only
   C:\FENYKL.BIN is read. Without a cable it tries C:\FENYKL.TST first: if it opens, it is read to
   LOAD, closed, removed (rpc_fremove == 0) and checked to be gone (fileif_exists == 0) before any
   header check, so a test payload runs at most once. A TST that fails to read, to be removed or
   the checks falls back to C:\FENYKL.BIN on the same boot; the BIN is never removed. The header and
   the word sum are checked, the D-cache is written back (dcache_flush_all) and the entry is called
   with D0 = load base, D1 = image size. Nothing is printed.

   Not on this body (E-M10 II loader): no card-mount gate word and no battery test are read; the
   E-PL8 equivalents of the E-M10 II gate 0x61843F64 and battery words were not traced. A
   power-button boot on a nearly empty battery may therefore start the task before the firmware
   powers off.

   Register convention (Panasonic ABI as observed): D0/D1 and A0/A1 are scratch, D2/D3/A2/A3 are
   preserved by every callee (the CALL register list is the callee's save list). The register list
   and frame size of each CALL are those of the firmware's own call sites of that function (checked
   by the tests). Firmware addresses are linker symbols (loader.ld). */
	.equ FACTOR,  0x606ed210	/* u32 power-on factor (key code of the wake source) */
	.equ POWER,   12		/* key 0xC "Powr": power button */
	.equ LOADED,  0xa0ab24d8	/* u8, bit n-1 = section_wait(n) done */
	.equ SEC1234, 0x0f		/* sections 1..4 */
	.equ FATMNT,  0xa0af1528	/* u16 fat_mounted[0] (uncached): 1 = FAT mounted */
	.equ DCFRUN,  0xa0af1004	/* u16 (uncached): bit 0 = DCF mount running on drive 0 */
	.equ KEY_USB, 0x400		/* ui_key_get_state: 1 = no cable */
	.equ LOAD,    0xbd9b0010	/* uncached alias of the 0xFF padding 0x7D9B0010.. (cached writes trap) */
	.equ MAXSZ,   0x00007df0	/* LOAD..the stub at 0x7D9B7E00 */
	.equ STKSZ,   0x4000		/* allocated by the kernel (stack base 0) */
	.equ MAGIC,   0x324c4e46	/* "FNL2" */
	.equ MODEL0,  0x4c502d45	/* "E-PL": header model, target.toml model zero-padded to 8 */
	.equ MODEL1,  0x00000038	/* "8\0\0\0" */
	.equ HDR,     0x1c		/* header size */
	.equ PRIO,    11		/* PER_WDT's priority (task table; OlyTaskCreate does not remap) */
	.equ SECTRIES, 300
	.equ TRIES,   300
	.equ TICKS,   100		/* OlyTaskSleep ticks between tries */

	.section .hook,"ax"
	call fenykl_spawn,[d2,d3,a2,a3],0x20

	.text
fenykl_spawn:			/* entered by the hook: no prologue */
	mov (FACTOR),d0
	cmp POWER,d0
	bne 2f			/* not a power-button boot */
	mov SECTRIES,d2
1:	movbu (LOADED),d0
	and SEC1234,d0
	cmp SEC1234,d0
	beq 3f
	mov TICKS,d0
	call OlyTaskSleep,[d2],8
	add -1,d2
	bne 1b
	bra 2f
3:	mov PRIO,d0
	movhu d0,(4,sp)		/* OlyTaskCreate stack args: (4) pri u16, (8) stack size, (12) stack base */
	mov STKSZ,d0
	mov d0,(8,sp)
	clr d0				/* stack base 0: the kernel allocates it */
	mov d0,(12,sp)
	mov tname,a0		/* A0 = name, A1 = entry, D0 = 2 (create and start), D1 = exinf */
	mov fenykl_task,a1
	mov 2,d0
	clr d1
	call OlyTaskCreate,[d2,d3,a2,a3],0x34
2:	call task_self_end,[],8	/* what the replaced instruction did */
	ret [d2,d3,a2,a3],0x20

fenykl_task:			/* started by the kernel: explicit prologue */
	movm [d2,d3,a2,a3],(sp)
	add -16,sp
	mov TRIES,d2
1:	movhu (FATMNT),d0		/* card ready: FAT mounted, no DCF mount running */
	cmp 1,d0
	bne 9f
	movhu (DCFRUN),d0
	btst 1,d0
	beq 2f
9:	mov TICKS,d0
	call OlyTaskSleep,[d2],8
	add -1,d2
	bne 1b
	bra done			/* no card */
2:	mov KEY_USB,d0
	call ui_key_get_state,[d2,d3,a2],0x18
	cmp 1,d0
	beq 6f				/* no cable: TST, then BIN */
	mov path_bin,a2			/* a cable (or an unknown key): BIN only, read-only */
	bra try
6:	mov path_tst,a2			/* A2 = path being tried */
try:	mov a2,a0
	mov mode_r,a1
	call rpc_fopen,[],4		/* A0 = FILE* or 0 */
	mov a0,a3
	cmp 0,a3
	beq next			/* mounted, so the file is missing */
	mov LOAD,a0			/* rpc_fread(buf A0, size D0 = 1, n D1, fp A1) -> D0 bytes */
	mov 1,d0
	mov MAXSZ,d1
	mov a3,a1
	call rpc_fread,[d2,d3,a2,a3],0x18
	mov d0,d3			/* D3 = bytes read */
	mov a3,a0
	call rpc_fclose,[d2,a2,a3],0x10
	mov path_bin,a0
	cmp a0,a2
	beq check
	mov a2,a0			/* FENYKL.TST: never run it unless it is gone from the card */
	call rpc_fremove,[d2,a2,a3],0x18
	cmp 0,d0
	bne next
	mov a2,a0
	call fileif_exists,[],8
	cmp 0,d0
	bne next
check:	mov LOAD,a0
	mov (a0),d0
	cmp MAGIC,d0
	bne next
	mov (0x14,a0),d0
	cmp MODEL0,d0
	bne next
	mov (0x18,a0),d0
	cmp MODEL1,d0
	bne next
	mov (4,a0),d0
	cmp LOAD,d0
	bne next
	mov (8,a0),d1			/* D1 = image size */
	cmp d3,d1
	bhi next			/* size > bytes read */
	cmp HDR,d1
	bcs next			/* size < header */
	btst 3,d1
	bne next			/* size not a multiple of 4 */
	mov (0xc,a0),d0
	cmp d1,d0
	bcc next			/* entry offset >= size */
	cmp HDR,d0
	bcs next			/* entry offset in the header */
	mov LOAD+HDR,a1			/* sum32 of words [HDR, size) == hdr[4] */
	mov LOAD,d0
	add d1,d0
	mov d0,a3
	clr d0
3:	cmp a3,a1
	bcc 4f
	mov (a1),d1
	add d1,d0
	inc4 a1
	bra 3b
4:	mov (0x10,a0),d1
	cmp d1,d0
	bne next
	clr d0				/* the firmware's callers mask all levels around the flush */
	call irq_lock,[d2],8
	mov d0,d2			/* D2 = cookie */
	call dcache_flush_all,[d2],8	/* nothing is cached at LOAD (uncached alias); kept as on the E-M10 II */
	mov d2,d0
	call irq_unlock,[d2],8
	mov LOAD,a0
	mov (8,a0),d1			/* D1 = image size */
	mov (0xc,a0),d0
	add d0,a0			/* A0 = entry */
	mov LOAD,d0			/* D0 = load base */
	calls (a0)
	bra done
next:	mov path_bin,a0			/* the TST is missing or rejected: try the BIN once */
	cmp a0,a2
	beq done
	mov a0,a2
	bra try
done:	call task_self_end,[],8		/* ext_tsk: the task becomes dormant and is not restarted */
7:	mov 1000,d0
	call OlyTaskSleep,[d2],8
	bra 7b
tname:	.asciz "FENYKL"
path_tst: .asciz "C:\\FENYKL.TST"
path_bin: .asciz "C:\\FENYKL.BIN"
mode_r:	.asciz "r"
