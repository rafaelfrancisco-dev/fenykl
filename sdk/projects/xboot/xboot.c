/* Stage 1 for the PEN E-PL8: an epl8 FENYKL.BIN (the padding 0xBD9B0010.., 32 KiB) whose only job
   is to load the big plugin (target epl8x, up to 440 KiB) into the sec4 -> sec5 gap and run it.

   It does what the flashed loader does, one level up: C:\FENYKLX.TST first (read to 0xBE692000,
   closed, removed and checked gone before any check, so a test plugin runs at most once), then
   C:\FENYKLX.BIN, never removed. The image must be an FNL2 image of model "E-PL8X" with load
   0xBE692000, size <= bytes read and a multiple of 4, entry inside the code and the word sum right
   (py/fenykl/payload.py check_image, same order). The entry is then called on this task with D0 =
   load base and D1 = size, as the loader calls ours, and does not return in normal use.
   The card is ready (the loader waited for it) and a USB boot never gets here (lib/start.c). The
   log is started only when there is something to report (a warning: no image, a bad image), so a
   normal boot writes nothing. */
#include <fenykl.h>
#include <log.h>

#define X_LOAD 0xBE692000u	/* epl8x target.toml load */
#define X_MAX 0x6E000u		/* its max_size */
#define X_MAGIC 0x324C4E46u	/* "FNL2" */
#define X_MODEL0 0x4C502D45u	/* "E-PL" */
#define X_MODEL1 0x00005838u	/* "8X\0\0" */
#define X_HDR 0x1Cu
#define X_CHUNK 0x8000u		/* bytes per rpc_fread */

static FENYKL_LOG_MODULE(xb_log, "xboot", FENYKL_LOG_INFO);

static const char path_tst[] = "C:\\FENYKLX.TST";
static const char path_bin[] = "C:\\FENYKLX.BIN";

static uint32_t w(uint32_t off)
{
	return *(volatile uint32_t *)(X_LOAD + off);
}

/* Bytes read to X_LOAD, or -1 if the file does not open. */
static int read_file(const char *path)
{
	void *fp = fw_rpc_fopen(path, "r");
	uint32_t got = 0;
	int n;

	if (!fp)
		return -1;
	while (got < X_MAX) {
		uint32_t want = X_MAX - got < X_CHUNK ? X_MAX - got : X_CHUNK;

		n = fw_rpc_fread((void *)(X_LOAD + got), 1, want, fp);
		if (n <= 0)
			break;
		got += (uint32_t)n;
		if ((uint32_t)n < want)
			break;
	}
	fw_rpc_fclose(fp);
	return (int)got;
}

/* 0 if the loader would accept the image, else the number of the failed check. */
static int check(uint32_t got)
{
	uint32_t size, entry, sum = 0;

	if (got < X_HDR)
		return 1;
	if (w(0) != X_MAGIC)
		return 2;
	if (w(0x14) != X_MODEL0 || w(0x18) != X_MODEL1)
		return 3;
	if (w(4) != X_LOAD)
		return 4;
	size = w(8);
	if (size > got)
		return 5;
	if (size < X_HDR || size % 4u)
		return 6;
	entry = w(0xC);
	if (entry >= size || entry < X_HDR)
		return 7;
	for (uint32_t i = X_HDR; i < size; i += 4)
		sum += w(i);
	if (sum != w(0x10))
		return 8;
	return 0;
}

static void warn(const char *fmt, uint32_t a, uint32_t b)
{
	static bool started;
	static const struct fenykl_log_config quiet = { .max_level = FENYKL_LOG_WARN, .lazy = true };

	if (!started) {
		fenykl_log_init(&quiet);
		fenykl_log_task_start();
		started = true;
	}
	fenykl_log_warn(&xb_log, fmt, a, b);
}

void plugin_main(uint32_t load_base, uint32_t image_size)
{
	const char *path = path_tst;
	int got, bad;

	(void)load_base;
	(void)image_size;
	for (;;) {
		got = read_file(path);
		if (got >= 0 && path == path_tst) {
			/* never run a test plugin that is still on the card */
			int r = fw_rpc_fremove(path);
			void *fp = fw_rpc_fopen(path, "r");

			if (fp)
				fw_rpc_fclose(fp);
			if (r != 0 || fp) {
				warn("FENYKLX.TST not removed (%d, still there %d)", (uint32_t)r,
				     fp != NULL);
				got = -2;
			}
		}
		if (got >= 0) {
			bad = check((uint32_t)got);
			if (!bad) {
				void (*entry)(uint32_t, uint32_t) =
					(void (*)(uint32_t, uint32_t))(X_LOAD + w(0xC));

				fenykl_dcache_flush();
				entry(X_LOAD, w(8));
				return;
			}
			warn(path == path_tst ? "FENYKLX.TST rejected: check %d, %d bytes"
					      : "FENYKLX.BIN rejected: check %d, %d bytes",
			     (uint32_t)bad, (uint32_t)got);
		}
		if (path == path_bin)
			break;
		path = path_bin;
	}
	if (got == -1)
		warn("no FENYKLX.BIN on the card (%d %d)", 0, 0);
	/* returning ends this task; the log task (if started) writes the warnings */
}
