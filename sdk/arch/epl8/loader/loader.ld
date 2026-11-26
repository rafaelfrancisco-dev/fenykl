/* Links loader.S at its run addresses in main-code-01 (PEN E-PL8 v1.1, block 0 at 0x7D971020). */

OlyTaskCreate = 0x7d9b9c8c;
OlyTaskSleep = 0x7d9b990e;
task_self_end = 0x7d9b992a;
irq_lock = 0x7d9d7e68;
irq_unlock = 0x7d9d7eb1;
dcache_flush_all = 0x7d9cf33e;
rpc_fopen = 0x7de81c85;
rpc_fread = 0x7de81e17;
rpc_fclose = 0x7de81c8e;
rpc_fremove = 0x7de8204e;
fileif_exists = 0x7de82a7a;
ui_key_get_state = 0x7dabb75d;

SECTIONS
{
	/* Usr3 (USRSTART_THIRD): call task_self_end,[],8 */
	.hook 0x7dacb7f8 : { *(.hook) }
	/* top of the padding 0x7D9B0010..0x7D9B8000 (0xFF) in the code the entry copies at reset,
	   unreferenced; the payload area LOAD 0x7D9B0010..0x7D9B7E00 is below it */
	.text 0x7d9b7e00 : { *(.text) *(.data) *(.bss) }
}

ASSERT(SIZEOF(.hook) == 7, "the hook must replace exactly the 7-byte CALL")
ASSERT(SIZEOF(.text) <= 0x200, "the stub must end at 0x7D9B8000")
