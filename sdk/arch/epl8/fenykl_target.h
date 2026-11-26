/* PEN E-PL8 part of fenykl.h (included from there), the E-M10 II header with this body's evidence.
   FENYKL_LOAD_BASE and FENYKL_REGION_END come from target.toml via the build. Plugin code is started
   on CPU0 only (no cpu1 capability); hook wrappers run on the core of the firmware caller. Static
   analysis only: nothing here has run on an E-PL8 yet. */
#ifndef FENYKL_TARGET_H
#define FENYKL_TARGET_H

/* Uncached alias of a DRAM address, the E-M10 II rule; the E-PL8 firmware uses the same aliases (the
   entry copies 0x7D980000 to 0xBD980000 at 0x7D9711DA, .data 0x6048A540 is written as 0xA048A540):
   for buffers handed to file or DMA code. */
#define FENYKL_UNCACHED(p) ((void *)(((uint32_t)(p) & 0x3FFFFFFFu) | 0x80000000u))

/* FENYKL_TASK(fn) declares `void fn(void)` and defines a task entry `fn_task` to pass to
   fw_OlyTaskCreate. The kernel enters a task with `calls (a2)`, D0 = exinf and SP 4 below the stack
   top (0x7D982682..0x7D9826A1: the initial frame 20 bytes below the top, popped by the movm at
   0x7D9829D9; the trampoline 0x7D9829DD..0x7D9829E3); the entry ignores D0, gives the GCC function
   a stack frame of its own and, when fn returns, sleeps forever (the task is not deleted). */
#define FENYKL_TASK(fn)                                                                   \
	void fn(void);                                                                    \
	void fn##_task(void);                                                             \
	__asm__("\t.section .text.fenykl_task_" #fn ",\"ax\"\n"                           \
		"\t.global _" #fn "_task\n"                                               \
		"_" #fn "_task:\n"                                                        \
		"\tadd -12,sp\n"                                                          \
		"\tcall _" #fn ",[],0\n"                                                  \
		"1:\tmov 1000,d0\n"                                                       \
		"\tcall _fw_OlyTaskSleep,[],0\n"                                          \
		"\tbra 1b\n"                                                              \
		"\t.previous\n")

/* Priority of the library tasks (log flusher, cfg saver): PER_WDT's 11 (its task record next to the
   entry 0x7D9E364D; OlyTaskCreate passes priorities unchanged). 11 is the E-M10 II's 55 before that
   body's remap. Whether this body's tick ISR rotates the priority-11 ready queue, as the E-M10 II's
   does for 55, was not traced: until it is, a busy library task may starve the watchdog kicker. */
#define FENYKL_LIB_TASK_PRIO 11

/* The payload area is 32,240 bytes including .bss (link.ld): the log keeps 22 CPU0 records instead
   of 512 and a 1 KiB output buffer instead of 4 KiB (lib/log_int.h; the flusher writes more often),
   the cfg library reads and writes files of up to 512 bytes with 64 bytes of carried lines
   (include/cfg.h), and the settings rows take at most 1 option (include/ui.h). Together 26 KiB
   less than the E-M10 II, room for cfg and the settings rows. */
#if FENYKL_REGION_END - FENYKL_LOAD_BASE < 0x10000u
#define FENYKL_LOG_RING0_RECORDS 22u
#define FENYKL_LOG_OUT_SIZE 0x400u
#define FENYKL_CFG_BUF 512u
#define FENYKL_CFG_RAW 64u
#define FENYKL_UI_OPTS_MAX 1u
#else
/* The big region (target epl8x, 440 KiB): the library defaults, at most 8 settings rows in both tabs
   (lib/ui_epl8.c's L1 callbacks). */
#define FENYKL_UI_OPTS_MAX 8u
#endif

static inline uint32_t fenykl_irq_save(void)
{
	uint32_t psw = fw_psw_get();

	fw_irq_disable_all();
	return psw;
}

static inline void fenykl_irq_restore(uint32_t psw)
{
	fw_irq_mask_restore(psw);
}

/* Writes the D-cache back to DRAM and invalidates it, bracketed with irq_lock(0) as on the E-M10 II
   (the E-PL8 callers of dcache_flush_all were not all read). Task context, CPU0. */
static inline void fenykl_dcache_flush(void)
{
	unsigned int cookie = fw_irq_lock(0);

	fw_dcache_flush_all();
	fw_irq_unlock(cookie);
}

/* tslp_tsk's result on a timeout */
#define FENYKL_TASK_ETIMEOUT (-50)

/* malloc refuses more than 0x4000 bytes; OlyTaskCreate passes the priority to cre_tsk unchanged. */
static inline int fenykl_task_create(const char *name, void (*entry)(void), int prio,
				     uint32_t stack_bytes)
{
	void *stack = fw_malloc(stack_bytes);

	if (!stack)
		return -1;
	return fw_OlyTaskCreate(name, entry, 2, 0, prio, stack_bytes, stack);
}

static inline int fenykl_task_wait(int ticks)
{
	return fw_tslp_tsk(ticks);
}

static inline int fenykl_task_wake(int id)
{
	return fw_OlyTaskWakeup(id);
}

/* Slot words (sec4 vtables) lie in the watch unit's no-write range: lib/slots.c writes them
   through the uncached alias. */
#define FENYKL_SLOT_UNCACHED 1

/* Descriptor of a slot (fenykl_slot_<name>, generated from firmware.toml by fwapi.slot_asm).
   Replaced with FENYKL_SLOT_REPLACE, restored with fenykl_slot_restore (lib/slots.c). */
struct fenykl_slot {
	uint32_t address;  /* the pointer word the firmware calls through */
	uint32_t expected; /* its stock value, also the original to call (0 = empty slot) */
	uint32_t current;  /* the replacement while replaced, else 0 */
};

/* Hooks (hooks.c): fenykl_hook_install/remove patch from CPU0 and invalidate CPU0's I-cache only; a
   hook whose target CPU1/CPU2 may run is safe only under the rules in sdk/README.md (Hooks). */
/* On FENYKL_HOOK_EVERIFY and FENYKL_HOOK_EICACHE the old bytes are written back. */
#define FENYKL_HOOK_EICACHE (-3) /* the I-cache invalidate timed out */

/* Replaces the n bytes of firmware code at addr with `to` if they hold `from`, the way a hook
   install does (CPU0 I-cache only). 0 or FENYKL_HOOK_E*; EBYTES writes nothing, and on EVERIFY and
   EICACHE `from` is written back. Task context, CPU0. */
int fenykl_code_patch(uint32_t addr, const uint8_t *from, const uint8_t *to, unsigned int n)
	FENYKL_CPU0_ONLY("fenykl_code_patch");

/* I-cache invalidate of the executing core (hooks.c), with interrupts masked: CHCTR ICEN off, wait
   for !ICBUSY, ICINV, wait for !ICBUSY, entry value back; explicit values with the INV bits clear
   except the one ICINV write. Both waits are bounded; ICBUSY (bit 2) is inferred, no stock code of
   this body reads it. 0 or FENYKL_ICACHE_E*. Task context. */
#define FENYKL_ICACHE_EBUSY (-1)    /* busy before ICINV: nothing invalidated */
#define FENYKL_ICACHE_ETIMEOUT (-2) /* still busy after ICINV */
int fenykl_icache_invalidate(void);

struct fenykl_icache_stats {
	uint32_t runs;
	uint32_t timeouts;  /* runs that returned FENYKL_ICACHE_E* */
	uint32_t polls_max; /* most busy polls seen in one wait */
	uint32_t polls[2];  /* last run: busy polls before and after ICINV */
	uint16_t chctr[4];  /* last run: CHCTR at entry, ICEN off, after ICINV, at exit */
};
void fenykl_icache_get_stats(struct fenykl_icache_stats *out);

/* Core id of the executing core: 0 = CPU0, 1 = CPU1, 2 = CPU2. */
#define FENYKL_CORE_ID() (*(volatile uint32_t *)FW_CORE_ID)

/* Data other cores may read (lib/log_rec.c's CPU1 ring, empty here): whole 64-byte lines, accessed only
   through FENYKL_SHARED_PTR, the uncached alias. */
#define FENYKL_SHARED __attribute__((section(".shared"), aligned(64)))
#define FENYKL_SHARED_PTR(var) ((volatile __typeof__(var) *)FENYKL_UNCACHED(&(var)))

#endif
