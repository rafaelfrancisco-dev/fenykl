/*
 * Settings rows, PEN E-PL8 1.1 part (sdk/docs/ui.md; the option core is ui.c): one stock row per
 * option, drawn and edited by the camera's own menu code. Groups with FENYKL_UI_MENU_EXPOSURE get
 * rows at the end of Custom menu tab E (id 0x84A, Exp/ISO), the others the tab "K. Fenykl". Data
 * writes only, no code hook. Static analysis of the 1.1 image (sdk/docs/epl8.md 6); the
 * E-M10 II tab's mechanism (ui_em10ii.c) with this body's tables:
 *
 * - Tab K borrows tab id 0x8F1 (Accessory Port C, "C. Electronic Viewfinder": page 4 of the main
 *   menu, which this body never shows), as on the E-M10 II: tab record 2 (0x7E628264), tab -> config
 *   0x40 (0x7E612B30), config 0x40 (0x7E557EF4, list 0x4D, L1 empty), list 0x4D (14 variants at
 *   0x7E6111FC sharing the ids 0x7E611116), icon entry 12 (0x7E6283A0, the stock icon is kept).
 *   Unlike the E-M10 II, 0x8F1 has a ModeCheck rule (322, conditions 02 22 23 31 62 64; 0x22 is in
 *   the rules of the three Accessory Port tabs and of no Custom tab): its id word is re-keyed to the
 *   unused 0xF40, so the tab is enabled like an id without a rule. The install points config 0x40 at
 *   our L1 records and list 0x4D at our ids, retitles the tab record, adds K to the letter page
 *   record (0x7E6382C4: titles and helps) and to config 0x30's RIGHT / OK records (0x7E557E40), and
 *   appends 0x8F1 to the 14 variants of the Custom tab list 0x3D (0x7E610F84) last.
 *
 * - Tab E's row records (tab record 0x7E6282C8: {u16 0x84A, u16 15, title, rows*, ..}), its config
 *   0x37 (0x7E557FA8: L1 table + count) and its row-id list 0x44 (14 variants by key at 0x7E61142C,
 *   {u16 key, u16 n, u32 ids*} in sec4, the ids in .data) are copied into the plugin's RAM with the
 *   rows appended; pointer and count words are swapped, pointer first, the variants last.
 * - sec4 (0x7DFB0000..0x7E691800) lies in the watch unit's no-write range 0x7D951400..0x7EA49FFF
 *   (sdk/docs/epl8.md 3): every swap writes the uncached alias with CPU0's interrupts masked between two
 *   D-cache write-back-and-invalidates, as fenykl_code_patch does.
 * - OK or RIGHT on a row at level 1 finds its L1 record {0, row, 0, fn} and calls fn instead of
 *   creating the level-2 picker (0x7E2B8278..0x7E2B8287: fn stored at actuator +0x78, A0 = the
 *   actuator), then increments the level (0x7E2B82A9). The callback creates the stock option picker
 *   of the donor setting 0x1AD (10 entries, no per-id init, not in the wrap or dial lists) with
 *   menu_picker_create 0x7E2F8738, stores it where the stock path does (actuator +0x50 kind 0,
 *   +0x58 picker), checks it, installs our init (+0x2C) and handler (+0x48) and fills it.
 * - The option view reads a row's style once, from 70 {u16 row, u16 style} entries at 0x7E6283C8
 *   (0x7E3222AB..0x7E3222CF); a row without an entry gets an uninitialised style. No entry is
 *   free, so the open borrows entry 62 ({0x1BF, 1}, a row of no Custom tab) for its own row id,
 *   style 1 unchanged, and puts 0x1BF back on OK or MENU, or from fenykl_ui_tick after
 *   FUI_STYLE_HOLD_TICKS ticks. Only one option list is open at a time.
 * - The rows' ids 0xF41.. have no ModeCheck rule (479 records at 0x7E40AF5C, checked), so they are
 *   enabled in every mode; the value column shows the row's one value cell (value 0), whose label
 *   the plugin rewrites.
 * All callbacks run in the GUI task (CPU0); a call on another core is counted.
 */
#include "ui_int.h"

#define FUI_SEC4 0x08u			/* section_loaded bit of sec4 (the menu code and tables) */
#define FUI_TAB_E 0x84Au
#define FUI_ROW_OPT0 0xF41u		/* fresh row ids */
#define FUI_DONOR 0x1ADu
#define FUI_KIND_TEXT 5u
#define FUI_STYLE_HOLD_TICKS 15u	/* fenykl_ui_tick calls, ~100 ms each */
#define FUI_YIELD_WORDS 8u

#define FUI_TABREC_E 0x7E6282C8u	/* tab record 4 of 0x7E628278 */
#define FUI_TABREC_E_W0 0x000F084Au	/* {0x84A, 15 rows} */
#define FUI_ROWS_E 0x7E627AD4u
#define FUI_TABCFG_E 0x7E612AF0u	/* tab -> config entry 4 of 0x7E612AD0: {0x84A, 0x37} */
#define FUI_CFG_37 0x7E557FA8u		/* config 0x37 of the 80 at 0x7E5577A4 (0x7E2B7910) */
#define FUI_L1_E 0x7E55751Cu
#define FUI_VARIANTS_E 0x7E61142Cu
#define FUI_STYLES 0x7E6283C8u
#define FUI_STYLES_N 70u
#define FUI_STYLE_BORROW (FUI_STYLES + 4u * 62u)
#define FUI_STYLE_STOCK 0x000101BFu	/* {0x1BF, style 1} */
#define FUI_RULES 0x7E40AF5Cu		/* ModeCheck rules, 0x7E050906 */
#define FUI_RULES_N 479u
#define FUI_RULE_SIZE 12u
#define FUI_TAB_K 0x8F1u
#define FUI_RULE_REKEY 0xF40u		/* the id rule 322 gets: no row, tab or setting has it */
#define FUI_RULE_K (FUI_RULES + FUI_RULE_SIZE * 322u)
#define FUI_TABREC_K 0x7E628264u	/* tab record 2: {0x8F1, 2 rows, title, rows*, ..} */
#define FUI_TABREC_K_W0 0x000208F1u
#define FUI_TABREC_K_TITLE 0x03FF0004u	/* kind 4, lang 0x3FF */
#define FUI_TABREC_K_ROWS 0x7E6273A8u
#define FUI_EMPTY_TEXT 0x7E625174u	/* the text word of the stock kind-4 descriptors */
#define FUI_TABCFG_K 0x7E612B30u	/* {0x8F1, 0x40} */
#define FUI_CFG_40 0x7E557EF4u
#define FUI_LIST_4D 0x7E61172Cu		/* {u16 0x4D, u16 14 variants, variants*} */
#define FUI_VARIANTS_4D 0x7E6111FCu
#define FUI_IDS_4D 0x7E611116u		/* 0x3A, 0x1C0 (EVF Adjust, EVF Auto Switch) */
#define FUI_CFG_30 0x7E557E40u		/* the main menu's Custom letter list */
#define FUI_C30_RIGHT 0x7E554FB4u
#define FUI_C30_OK 0x7E5550A4u
#define FUI_PAGE_C 0x7E6382C4u		/* the Custom page record: {u16 3, u16 n, titles*, helps*} */
#define FUI_PAGE_TITLES 0x7E637990u
#define FUI_PAGE_HELPS 0x7E637B64u
#define FUI_LIST_3D 0x7E6110ECu		/* the Custom tab list */
#define FUI_VARIANTS_3D 0x7E610F84u
#define FUI_ICON_K 0x7E6283A0u		/* {0x8F1, bright 0xE, dim 0x1C, 0} */
#define FUI_TAB_FIRST 0x846u
#define FUI_KIND_LANG 4u
#define FUI_REC_STRIDE 24u
#define FUI_CELL_STRIDE 12u
#define FUI_PICKER_HANDLERS 0x604A0F64u	/* .data, copied to picker +0x30..+0x48 (0x7E2FD95C) */
#define FUI_PICKER_STOCK_FN 0x7E2FEB66u

/* Picker fields (constructor 0x7E2FD944, stock init 0x7E2FDA01, handler 0x7E2FEB66) */
#define FUI_PK_INIT 0x2Cu
#define FUI_PK_HANDLER 0x48u
#define FUI_PK_ID 0x50u			/* u16 setting id */
#define FUI_PK_N 0x52u			/* u16 entries */
#define FUI_PK_CUR 0x54u		/* u16 cursor */
#define FUI_PK_DIS 0x58u		/* u16 [n]: 0 = selectable */
#define FUI_PK_VALS 0x5Cu		/* u32 [n] */
#define FUI_PK_NOWRAP 0x60u
#define FUI_PK_FIRST 0x64u		/* first and last selectable entry */
#define FUI_PK_LAST 0x68u
#define FUI_PK_DIAL 0x78u
#define FUI_ACT_KIND 0x50u		/* actuator: level-2 kind, picker (0x7E2B8298, 0x7E2B82A6) */
#define FUI_ACT_PICKER 0x58u

#define FUI_EV_OK 0x900Cu
#define FUI_EV_SET 0x972Bu
#define FUI_EV_MENU 0x900Eu
#define FUI_EV_RESHOW 0x971Du
#define FUI_PK_DONE 2u
#define FUI_PK_CANCEL 3u

#define FUI_N(a) (sizeof(a) / sizeof((a)[0]))

static const char *const fui_bool_names[2] = { "Off", "On" };
static const char fui_s_tab[] = "K. Fenykl";
static const char fui_s_letter[] = "Fenykl";
static const char fui_s_letter_help[] = "Fenykl plugin settings.";

static const struct fui_expect fui_fixed[] = {
	{ FUI_TABCFG_E, 4, FUI_TAB_E, "tab E config id" },
	{ FUI_TABCFG_E + 4u, 4, 0x37, "tab E config" },
	{ FUI_CFG_37, 4, 0x37, "cfg 37 id" },
	{ FUI_CFG_37 + 4u, 4, 4, "cfg 37 kind" },
	{ FUI_CFG_37 + 8u, 4, 0x44, "cfg 37 list" },
	{ FUI_TABREC_E + 4u, 4, 0x02140004u, "tab E title" },
	{ FUI_PICKER_HANDLERS + 0x18u, 4, FUI_PICKER_STOCK_FN, "picker handler" },
	{ FUI_STYLE_BORROW, 4, FUI_STYLE_STOCK, "style 62" },
	{ FUI_TABCFG_K, 4, FUI_TAB_K, "tab K config id" },
	{ FUI_TABCFG_K + 4u, 4, 0x40, "tab K config" },
	{ FUI_CFG_40, 4, 0x40, "cfg 40 id" },
	{ FUI_CFG_40 + 4u, 4, 4, "cfg 40 kind" },
	{ FUI_CFG_40 + 8u, 4, 0x4D, "cfg 40 list" },
	{ FUI_LIST_4D, 4, FUI_EPL8_VARIANTS << 16 | 0x4Du, "list 4D" },
	{ FUI_LIST_4D + 4u, 4, FUI_VARIANTS_4D, "list 4D variants" },
	{ FUI_CFG_30, 4, 0x30, "cfg 30 id" },
	{ FUI_CFG_30 + 4u, 4, 4, "cfg 30 kind" },
	{ FUI_CFG_30 + 8u, 4, 0x3D, "cfg 30 list" },
	{ FUI_LIST_3D, 4, FUI_EPL8_VARIANTS << 16 | 0x3Du, "list 3D" },
	{ FUI_LIST_3D + 4u, 4, FUI_VARIANTS_3D, "list 3D variants" },
	{ FUI_TABREC_K + 0x10u, 4, 0x7E6281DCu, "tab K record" },
	{ FUI_ICON_K, 4, 0x000E0000u | FUI_TAB_K, "tab K icon" },
	{ FUI_RULE_K + 8u, 4, 6, "rule 322 count" },
};

/* --- labels and value cells --- */

static struct fui_desc fui_text(const char *s)
{
	return (struct fui_desc){ FUI_KIND_TEXT, 0, (uint32_t)s };
}

static struct fui_desc fui_value_desc(const struct fenykl_cfg_opt *o, unsigned int v)
{
	return fui_text(o->type == FENYKL_CFG_BOOL ? fui_bool_names[v & 1u] : o->names[v]);
}

static bool fui_cell_put(struct fui_cell *c, struct fui_desc d)
{
	bool changed = fenykl_rd32((uint32_t)&c->d.text) != d.text;

	if (changed)
		fenykl_wr32((uint32_t)&c->d.text, d.text);
	return changed;
}

/* --- sec4 words --- */

/* Stores to in the word at a if it holds from, through the uncached alias, CPU0's interrupts
   masked between two D-cache write-back-and-invalidates. True if it reads back as to. */
static bool fui_cas(uint32_t a, uint32_t from, uint32_t to)
{
	uint32_t u = (uint32_t)FENYKL_UNCACHED(a), psw;
	bool ok;

	fenykl_dcache_flush();
	psw = fenykl_irq_save();
	ok = fenykl_rd32(u) == from;
	if (ok) {
		fenykl_wr32(u, to);
		ok = fenykl_rd32(u) == to;
	}
	fenykl_irq_restore(psw);
	fenykl_dcache_flush();
	return ok;
}

/* --- the borrowed style entry --- */

static uint32_t fui_style_key(unsigned int i)
{
	return (FUI_STYLE_STOCK & 0xFFFF0000u) | (FUI_ROW_OPT0 + i);
}

static bool fui_fresh(unsigned int id);

static void fui_style_take(unsigned int i)
{
	uint32_t key = fui_style_key(i), cur = fenykl_rd32(FUI_STYLE_BORROW);

	/* stock, or a key of ours that a list left without OK or MENU */
	if (cur != FUI_STYLE_STOCK && !fui_fresh(cur & 0xFFFFu)) {
		fenykl_log_err(&fenykl_ui_log, "style 62 holds %08x: not keyed", cur);
		return;
	}
	if (cur != key && !fui_cas(FUI_STYLE_BORROW, cur, key)) {
		fenykl_log_err(&fenykl_ui_log, "style 62 store failed (%08x)", cur);
		return;
	}
	fui.style_ticks = FUI_STYLE_HOLD_TICKS;
	fui.style_key = key;
}

static void fui_style_give_back(const char *why)
{
	uint32_t key = fui.style_key;

	if (!key)
		return;
	/* the open lists only ever key it to one of ours, so put it back from whichever */
	fui.style_key = 0;
	if (fui_cas(FUI_STYLE_BORROW, key, FUI_STYLE_STOCK))
		fenykl_log_dbg(&fenykl_ui_log, "style 62 back (%s)", why);
	else
		fenykl_log_err(&fenykl_ui_log, "style 62 holds %08x, not %08x (%s): left",
			       fenykl_rd32(FUI_STYLE_BORROW), key, why);
}

/* --- option lists (GUI task) --- */

static void fui_picker_fill(uint32_t pk)
{
	const struct fenykl_cfg_opt *o = fui.opts[fui.row];
	uint32_t vals = fenykl_rd32(pk + FUI_PK_VALS), dis = fenykl_rd32(pk + FUI_PK_DIS);
	unsigned int n = fui_nvalues(o);

	if (pk != fui.pk || n > fui.cap) {
		fui.st.refused++;
		fenykl_log_err(&fenykl_ui_log, "init: picker %08x (ours %08x, room %u): not filled",
			       pk, fui.pk, fui.cap);
		return;
	}
	for (unsigned int k = 0; k < n; k++) {
		fenykl_wr32(vals + 4u * k, k);
		fenykl_wr16(dis + 2u * k, 0);
	}
	fenykl_wr16(pk + FUI_PK_N, n);
	fenykl_wr32(pk + FUI_PK_FIRST, 0);
	fenykl_wr32(pk + FUI_PK_LAST, n - 1u);
	fenykl_wr16(pk + FUI_PK_CUR, fui_value(o));
}

static unsigned int fui_picker_ok(uint32_t pk)
{
	const struct fenykl_cfg_opt *o = fui.opts[fui.row];
	unsigned int v = fenykl_rd16(pk + FUI_PK_CUR);

	if (pk != fui.pk || v >= fui_nvalues(o)) {
		fui.st.refused++;
		fenykl_log_err(&fenykl_ui_log, "OK: picker %08x (ours %08x) at %u: nothing set", pk,
			       fui.pk, v);
		return FUI_PK_DONE;
	}
	fui_set(o, (int32_t)v);
	fui_cell_put(&fui.t.vals[fui.row], fui_value_desc(o, fui_value(o)));
	return FUI_PK_DONE;
}

static int fui_cb_init(void *pk)
{
	fui_count_core();
	fui_picker_fill((uint32_t)pk);
	return 0;
}
FENYKL_CALLBACK(menu_row, fui_cb_init);

static unsigned int fui_cb_picker(void *pk, unsigned int code, unsigned int param)
{
	unsigned int r;

	fui_count_core();
	if (code == FUI_EV_OK || code == FUI_EV_SET) {
		r = fui_picker_ok((uint32_t)pk);
		fui_style_give_back("ok");
		return r;
	}
	r = fw_call_menu_picker(FUI_PICKER_STOCK_FN, pk, code, param);
	if (code == FUI_EV_MENU)
		fui_style_give_back("menu");
	if (code == FUI_EV_MENU || code == FUI_EV_RESHOW)
		fenykl_log_info(&fenykl_ui_log, "%s: event %04x param %x -> stock %u",
				fui.opts[fui.row]->name, code, param, r);
	else
		fenykl_log_dbg(&fenykl_ui_log, "picker event %04x param %x -> stock %u", code, param,
			       r);
	return r;
}
FENYKL_CALLBACK(menu_picker, fui_cb_picker);

/* The handler of a picker that failed the check: closes the list (the stock MENU result). */
static unsigned int fui_cb_cancel(void *pk, unsigned int code, unsigned int param)
{
	fui_count_core();
	fui_style_give_back("cancel");
	fenykl_log_warn(&fenykl_ui_log, "refused picker %08x: event %04x param %x -> cancel",
			(uint32_t)pk, code, param);
	return FUI_PK_CANCEL;
}
FENYKL_CALLBACK(menu_picker, fui_cb_cancel);

/* A picker that failed a check: its stock OK would write setting 0x1AD, so every event cancels. */
static void fui_refuse(uint32_t pk, uint32_t h)
{
	fui.st.refused++;
	if (h == FUI_PICKER_STOCK_FN)
		fenykl_wr32(pk + FUI_PK_HANDLER, FENYKL_CB(menu_picker, fui_cb_cancel));
}

/* Replaces the picker's arrays by blocks of n entries from the allocator of its stock init
   (0x7E227D34 -> malloc 0x7D973107; the arrays are freed through 0x7E227D48 -> free). */
static bool fui_grow(uint32_t pk, unsigned int n)
{
	void *dis = fw_malloc(2u * n), *vals = fw_malloc(4u * n);

	if (!dis || !vals) {
		if (dis)
			fw_free(dis);
		if (vals)
			fw_free(vals);
		fenykl_log_err(&fenykl_ui_log, "realloc n %u: no memory", n);
		return false;
	}
	fw_free((void *)fenykl_rd32(pk + FUI_PK_DIS));
	fw_free((void *)fenykl_rd32(pk + FUI_PK_VALS));
	fenykl_wr32(pk + FUI_PK_DIS, (uint32_t)dis);
	fenykl_wr32(pk + FUI_PK_VALS, (uint32_t)vals);
	fui.st.reallocs++;
	return true;
}

/* The L1 callback's work for option i, act = the tab's actuator: always leaves a picker. */
static void fui_row_open(uint32_t act, unsigned int i)
{
	const struct fenykl_cfg_opt *o = fui.opts[i];
	const uint32_t key[2] = { FUI_DONOR, 0 };
	uint32_t pk, h, id, cap;
	unsigned int n = fui_nvalues(o);

	fui_count_core();
	/* first: level 2 builds the option view after this callback, whatever it does */
	if (fui.installed)
		fui_style_take(i);
	fenykl_log_info(&fenykl_ui_log, "open row %u id %x: style 62 %08x", i, FUI_ROW_OPT0 + i,
			fenykl_rd32(FUI_STYLE_BORROW));
	pk = (uint32_t)fw_menu_picker_create(key, 0);
	fenykl_wr32(act + FUI_ACT_PICKER, pk);
	fenykl_wr32(act + FUI_ACT_KIND, 0);
	if (!fenykl_dram_ptr(pk, 4)) {
		fui.st.refused++;
		fenykl_log_err(&fenykl_ui_log, "%s: no picker (%08x)", o->name, pk);
		return;
	}
	h = fenykl_rd32(pk + FUI_PK_HANDLER);
	id = fenykl_rd16(pk + FUI_PK_ID);
	cap = fenykl_rd16(pk + FUI_PK_N);
	if (h != FUI_PICKER_STOCK_FN || id != FUI_DONOR || !cap ||
	    !fenykl_dram_ptr(fenykl_rd32(pk + FUI_PK_DIS), 2) ||
	    !fenykl_dram_ptr(fenykl_rd32(pk + FUI_PK_VALS), 4)) {
		fenykl_log_err(&fenykl_ui_log, "%s: picker %08x refused", o->name, pk);
		fenykl_log_err(&fenykl_ui_log, "handler %08x, id %x, n %u", h, id, cap);
		fui_refuse(pk, h);
		return;
	}
	if (n > cap && !fui_grow(pk, n)) {
		fui_refuse(pk, h);
		return;
	}
	fui.row = i;
	fui.pk = pk;
	fui.cap = n > cap ? n : cap;
	fui_list_open();
	fenykl_wr32(pk + FUI_PK_NOWRAP, 0);
	fenykl_wr32(pk + FUI_PK_DIAL, 0);
	fenykl_wr32(pk + FUI_PK_INIT, FENYKL_CB(menu_row, fui_cb_init));
	fenykl_wr32(pk + FUI_PK_HANDLER, FENYKL_CB(menu_picker, fui_cb_picker));
	fui_picker_fill(pk);
	fenykl_log_info(&fenykl_ui_log, "%s: picker %08x, n %u -> %u", o->name, pk, cap, n);
	fenykl_log_info(&fenykl_ui_log, "%s: cur %u", o->name, fenykl_rd16(pk + FUI_PK_CUR));
}

#define FUI_ROW_CB(n)						\
	static int fui_cb_row##n(void *act)			\
	{							\
		fui_row_open((uint32_t)act, n);			\
		return 0;					\
	}							\
	FENYKL_CALLBACK(menu_row, fui_cb_row##n)

_Static_assert(FUI_EPL8_OPTS <= 8, "L1 callbacks for at most 8 option rows");
FUI_ROW_CB(0);
FUI_ROW_CB(1);
FUI_ROW_CB(2);
FUI_ROW_CB(3);
FUI_ROW_CB(4);
FUI_ROW_CB(5);
FUI_ROW_CB(6);
FUI_ROW_CB(7);

static uint32_t fui_row_cb(unsigned int i)
{
	static const uint32_t cb[] = {
		FENYKL_CB(menu_row, fui_cb_row0), FENYKL_CB(menu_row, fui_cb_row1),
		FENYKL_CB(menu_row, fui_cb_row2), FENYKL_CB(menu_row, fui_cb_row3),
		FENYKL_CB(menu_row, fui_cb_row4), FENYKL_CB(menu_row, fui_cb_row5),
		FENYKL_CB(menu_row, fui_cb_row6), FENYKL_CB(menu_row, fui_cb_row7),
	};

	return cb[i];
}

/* --- tables (task) --- */

static void fui_add(uint32_t addr, uint32_t stock, uint32_t ours)
{
	fui.w[fui.nwords++] = (struct fui_word){ addr, stock, ours };
}

static bool fui_in_e(const struct fenykl_cfg_opt *o)
{
	return o->group->menu == FENYKL_UI_MENU_EXPOSURE;
}

/* Our copy of the n ids at stock with tab E's option rows appended; variants with the same ids share
   it. NULL when all FUI_EPL8_ID_LISTS are taken. */
static const uint16_t *fui_id_list(const uint16_t *stock, unsigned int n)
{
	struct fui_tables *t = &fui.t;
	unsigned int j;

	for (j = 0; j < t->nlists; j++)
		if (t->nids[j] == n && !memcmp(t->ids[j], stock, 2u * n))
			return t->ids[j];
	if (j == FUI_EPL8_ID_LISTS)
		return NULL;
	memcpy(t->ids[j], stock, 2u * n);
	for (unsigned int i = 0, e = 0; i < fui.nopts; i++)
		if (fui_in_e(fui.opts[i]))
			t->ids[j][n + e++] = (uint16_t)(FUI_ROW_OPT0 + i);
	t->nids[j] = (uint16_t)n;
	t->nlists++;
	return t->ids[j];
}

static struct fui_rec fui_open_rec(unsigned int tab)
{
	return (struct fui_rec){ 1, (uint16_t)tab, 0, 0, 0xF, 1, 0 };
}

/* Every option's value cells and row record; tab E's go after its stock rows and L1 records, tab
   K's into its own tables. false (logged) if the values do not fit. */
static bool fui_build_rows(void)
{
	struct fui_tables *t = &fui.t;
	struct fui_cell *cells = t->cells;
	unsigned int ncells = 0;

	fui.ne = fui.nk = 0;
	memcpy(t->rows, (const void *)FUI_ROWS_E, sizeof(struct fui_row) * FUI_EPL8_STOCK_ROWS);
	memcpy(t->l1, (const void *)FUI_L1_E, sizeof(struct fui_l1) * FUI_EPL8_STOCK_L1);
	for (unsigned int i = 0; i < fui.nopts; i++) {
		const struct fenykl_cfg_opt *o = fui.opts[i];
		unsigned int n = fui_nvalues(o), id = FUI_ROW_OPT0 + i;
		struct fui_row row;
		struct fui_l1 l1 = { 0, (uint16_t)id, 0, fui_row_cb(i) };

		if (ncells + n > FUI_EPL8_CELLS) {
			fenykl_log_err(&fenykl_ui_log, "%u values in all, at most %u", ncells + n,
				       FUI_EPL8_CELLS);
			return false;
		}
		for (unsigned int k = 0; k < n; k++)
			cells[k] = (struct fui_cell){ k, fui_value_desc(o, k) };
		t->vals[i] = (struct fui_cell){ 0, fui_value_desc(o, fui_value(o)) };
		row = (struct fui_row){
			(uint16_t)id, 1, n, fui_text(o->label), fui_text(o->group->label),
			(uint32_t)&t->vals[i], 0, (uint32_t)cells,
		};
		if (fui_in_e(o)) {
			t->rows[FUI_EPL8_STOCK_ROWS + fui.ne] = row;
			t->l1[FUI_EPL8_STOCK_L1 + fui.ne] = l1;
			fui.ne++;
		} else {
			t->k_rows[fui.nk] = row;
			t->k_l1[fui.nk] = l1;
			t->k_ids[fui.nk] = (uint16_t)id;
			fui.nk++;
		}
		cells += n;
		ncells += n;
	}
	return true;
}

/* Tab E's words: config 0x37's L1 table, the tab record, list 0x44's variants last. */
static bool fui_build_e(void)
{
	struct fui_tables *t = &fui.t;

	t->nlists = 0;
	/* config 0x37: the L1 table, then its count */
	fui_add(FUI_CFG_37 + 0xCu, FUI_L1_E, (uint32_t)t->l1);
	fui_add(FUI_CFG_37 + 0x10u, FUI_EPL8_STOCK_L1, FUI_EPL8_STOCK_L1 + fui.ne);
	/* tab record: the rows, then the count */
	fui_add(FUI_TABREC_E + 0xCu, FUI_ROWS_E, (uint32_t)t->rows);
	fui_add(FUI_TABREC_E, FUI_TABREC_E_W0, (FUI_EPL8_STOCK_ROWS + fui.ne) << 16 | FUI_TAB_E);
	/* the row-id variants last: the rows appear with everything behind them in place */
	for (unsigned int k = 0; k < FUI_EPL8_VARIANTS; k++) {
		uint32_t v = FUI_VARIANTS_E + 8u * k, w0 = fenykl_rd32(v), ids = fenykl_rd32(v + 4u);
		const uint16_t *l;
		unsigned int n = w0 >> 16;

		if ((w0 & 0xFFFFu) != k || !n || n > FUI_EPL8_VARIANT_MAX || !fenykl_dram_ptr(ids, 2)) {
			fenykl_log_err(&fenykl_ui_log, "variant %u: %08x %08x", k, w0, ids);
			return false;
		}
		if (n < 2)
			continue; /* the one-row variants (keys 6, 9, 10): left stock */
		l = fui_id_list((const uint16_t *)ids, n);
		if (!l) {
			fenykl_log_err(&fenykl_ui_log, "variant %u: more than %u distinct lists", k,
				       FUI_EPL8_ID_LISTS);
			return false;
		}
		fui_add(v + 4u, ids, (uint32_t)l);
		fui_add(v, w0, (n + fui.ne) << 16 | k);
	}
	return true;
}

/* Tab K's words, the Custom tab list's variants last: the tab appears only with everything behind
   it in place. */
static void fui_build_k(void)
{
	struct fui_tables *t = &fui.t;

	for (unsigned int i = 0; i < FUI_EPL8_TABS; i++)
		t->tabs[i] = (uint16_t)(FUI_TAB_FIRST + i);
	t->tabs[FUI_EPL8_TABS] = FUI_TAB_K;
	memcpy(t->titles, (const void *)FUI_PAGE_TITLES, FUI_CELL_STRIDE * FUI_EPL8_TABS);
	memcpy(t->helps, (const void *)FUI_PAGE_HELPS, FUI_CELL_STRIDE * FUI_EPL8_TABS);
	t->titles[FUI_EPL8_TABS] = (struct fui_cell){ FUI_TAB_K, fui_text(fui_s_letter) };
	t->helps[FUI_EPL8_TABS] = (struct fui_cell){ FUI_TAB_K, fui_text(fui_s_letter_help) };
	memcpy(t->c30_right, (const void *)FUI_C30_RIGHT, FUI_REC_STRIDE * FUI_EPL8_TABS);
	memcpy(t->c30_ok, (const void *)FUI_C30_OK, FUI_REC_STRIDE * FUI_EPL8_TABS);
	t->c30_right[FUI_EPL8_TABS] = fui_open_rec(FUI_TAB_K);
	t->c30_ok[FUI_EPL8_TABS] = fui_open_rec(FUI_TAB_K);

	/* 0x8F1's ModeCheck rule goes to an id nobody asks for: the tab is enabled */
	fui_add(FUI_RULE_K, FUI_TAB_K, FUI_RULE_REKEY);
	/* config 0x40: L1 grows from 0; RIGHT and OK keep the EVF rows' records (ids not listed) */
	fui_add(FUI_CFG_40 + 0xCu, 0, (uint32_t)t->k_l1);
	fui_add(FUI_CFG_40 + 0x10u, 0, fui.nk);
	/* row-id list 0x4D: every variant gets our ids */
	for (unsigned int k = 0; k < FUI_EPL8_VARIANTS; k++) {
		uint32_t v = FUI_VARIANTS_4D + 8u * k;

		fui_add(v + 4u, FUI_IDS_4D, (uint32_t)t->k_ids);
		fui_add(v, 2u << 16 | k, fui.nk << 16 | k);
	}
	/* tab record: rows, then the count; the title text, then its kind */
	fui_add(FUI_TABREC_K + 0xCu, FUI_TABREC_K_ROWS, (uint32_t)t->k_rows);
	fui_add(FUI_TABREC_K, FUI_TABREC_K_W0, fui.nk << 16 | FUI_TAB_K);
	fui_add(FUI_TABREC_K + 8u, FUI_EMPTY_TEXT, (uint32_t)fui_s_tab);
	fui_add(FUI_TABREC_K + 4u, FUI_TABREC_K_TITLE, FUI_KIND_TEXT);
	/* letter list: titles and helps, then the count both share */
	fui_add(FUI_PAGE_C + 4u, FUI_PAGE_TITLES, (uint32_t)t->titles);
	fui_add(FUI_PAGE_C + 8u, FUI_PAGE_HELPS, (uint32_t)t->helps);
	fui_add(FUI_PAGE_C, FUI_EPL8_TABS << 16 | 3u, (FUI_EPL8_TABS + 1u) << 16 | 3u);
	/* letter list open records */
	fui_add(FUI_CFG_30 + 0x14u, FUI_C30_RIGHT, (uint32_t)t->c30_right);
	fui_add(FUI_CFG_30 + 0x1Cu, FUI_C30_OK, (uint32_t)t->c30_ok);
	fui_add(FUI_CFG_30 + 0x18u, FUI_EPL8_TABS, FUI_EPL8_TABS + 1u);
	fui_add(FUI_CFG_30 + 0x20u, FUI_EPL8_TABS, FUI_EPL8_TABS + 1u);
	/* the Custom tab list last */
	for (unsigned int k = 0; k < FUI_EPL8_VARIANTS; k++) {
		uint32_t v = FUI_VARIANTS_3D + 8u * k;

		fui_add(v + 4u, fenykl_rd32(v + 4u), (uint32_t)t->tabs);
		fui_add(v, FUI_EPL8_TABS << 16 | k, (FUI_EPL8_TABS + 1u) << 16 | k);
	}
}

/* The tables and the words to swap in install order. false (logged) if a stock table does not
   fit. */
static bool fui_build(void)
{
	fui.nwords = 0;
	if (!fui_build_rows())
		return false;
	if (fui.ne && !fui_build_e())
		return false;
	if (fui.nk)
		fui_build_k();
	return true;
}

/* --- checks (task) --- */

static bool fui_fresh(unsigned int id)
{
	return id >= FUI_ROW_OPT0 && id < FUI_ROW_OPT0 + fui.nopts;
}

/* The stock lists tab K extends: tab ids A..J in every variant, their letter titles, helps and
   open records. */
static bool fui_check_lists(void)
{
	bool ok = true;

	for (unsigned int k = 0; k < FUI_EPL8_VARIANTS; k++) {
		uint32_t v = FUI_VARIANTS_3D + 8u * k, ids = fenykl_rd32(v + 4u);

		if (fenykl_rd32(v) != (FUI_EPL8_TABS << 16 | k) || !fenykl_dram_ptr(ids, 2)) {
			fenykl_log_err(&fenykl_ui_log, "tab list variant %u: %08x %08x", k,
				       fenykl_rd32(v), ids);
			ok = false;
			continue;
		}
		for (unsigned int i = 0; i < FUI_EPL8_TABS; i++)
			if (fenykl_rd16(ids + 2u * i) != FUI_TAB_FIRST + i) {
				fenykl_log_err(&fenykl_ui_log, "tab list variant %u: tab %u is %x", k, i,
					       fenykl_rd16(ids + 2u * i));
				ok = false;
			}
	}
	for (unsigned int k = 0; k < FUI_EPL8_VARIANTS; k++)
		if (fenykl_rd32(FUI_VARIANTS_4D + 8u * k) != (2u << 16 | k)) {
			fenykl_log_err(&fenykl_ui_log, "list 4D variant %u: %08x", k,
				       fenykl_rd32(FUI_VARIANTS_4D + 8u * k));
			ok = false;
		}
	for (unsigned int i = 0; i < FUI_EPL8_TABS; i++) {
		unsigned int id = FUI_TAB_FIRST + i;
		uint32_t r = FUI_C30_RIGHT + FUI_REC_STRIDE * i, o = FUI_C30_OK + FUI_REC_STRIDE * i;
		const struct fui_expect e[] = {
			{ FUI_PAGE_TITLES + FUI_CELL_STRIDE * i, 4, id, "letter title" },
			{ FUI_PAGE_HELPS + FUI_CELL_STRIDE * i, 4, id, "letter help" },
			{ r, 4, 1, "letter RIGHT" }, { r + 4u, 4, id, "letter RIGHT row" },
			{ r + 8u, 4, 0, "letter RIGHT fn" }, { r + 12u, 4, 0xF, "letter RIGHT group" },
			{ r + 16u, 4, 1, "letter RIGHT target" },
			{ o, 4, 1, "letter OK" }, { o + 4u, 4, id, "letter OK row" },
			{ o + 8u, 4, 0, "letter OK fn" }, { o + 12u, 4, 0xF, "letter OK group" },
			{ o + 16u, 4, 1, "letter OK target" },
		};

		ok = fui_check_words(e, FUI_N(e)) && ok;
	}
	return ok;
}

static bool fui_check(void)
{
	bool ok = fui_check_words(fui_fixed, FUI_N(fui_fixed));

	for (unsigned int i = 0; i < fui.nwords; i++) {
		uint32_t v = fenykl_rd32(fui.w[i].addr);

		if (v == fui.w[i].stock)
			continue;
		fenykl_log_err(&fenykl_ui_log, "stock MISMATCH word %u %08x = %08x, expected %08x",
			       i, fui.w[i].addr, v, fui.w[i].stock);
		ok = false;
	}
	for (unsigned int i = 0; i < FUI_EPL8_STOCK_ROWS; i++)
		if (fui.t.rows[i].id != fenykl_rd16(FUI_ROWS_E + sizeof(struct fui_row) * i) ||
		    fui_fresh(fui.t.rows[i].id)) {
			fenykl_log_err(&fenykl_ui_log, "row %u: id %x", i, fui.t.rows[i].id);
			ok = false;
		}
	for (unsigned int i = 0; i < FUI_STYLES_N; i++)
		if (fui_fresh(fenykl_rd16(FUI_STYLES + 4u * i))) {
			fenykl_log_err(&fenykl_ui_log, "style %u holds a fresh id", i);
			ok = false;
		}
	for (unsigned int i = 0; i < FUI_RULES_N; i++) {
		unsigned int id = fenykl_rd16(FUI_RULES + FUI_RULE_SIZE * i);

		/* rule 322 is 0x8F1's only one (the swap checks it); none may hold the new key */
		if (fui_fresh(id) || id == FUI_RULE_REKEY || (id == FUI_TAB_K && i != 322u)) {
			fenykl_log_err(&fenykl_ui_log, "mode rule %u for %x", i, id);
			ok = false;
		}
	}
	return fui_check_lists() && ok;
}

/* --- install (task) --- */

static unsigned int fui_unwind(void)
{
	unsigned int left = 0;

	while (fui.done) {
		const struct fui_word *w = &fui.w[--fui.done];

		if (fui.done % FUI_YIELD_WORDS == 0)
			fenykl_task_sleep(1);
		if (fui_cas(w->addr, w->ours, w->stock))
			continue;
		left++;
		fenykl_log_err(&fenykl_ui_log, "unwind: %08x holds %08x, not ours: left", w->addr,
			       fenykl_rd32(w->addr));
	}
	return left;
}

static int fui_swap(void)
{
	for (fui.done = 0; fui.done < fui.nwords; fui.done++) {
		const struct fui_word *w = &fui.w[fui.done];

		if (fui.done && fui.done % FUI_YIELD_WORDS == 0)
			fenykl_task_sleep(1);
		if (fui_cas(w->addr, w->stock, w->ours))
			continue;
		fenykl_log_err(&fenykl_ui_log, "install: %08x holds %08x, expected %08x: rolled back",
			       w->addr, fenykl_rd32(w->addr), w->stock);
		fui_unwind();
		return FENYKL_UI_ESTOCK;
	}
	return 0;
}

int fenykl_ui_install_opts(const struct fenykl_cfg_opt *begin, const struct fenykl_cfg_opt *end)
{
	uint32_t t0 = FENYKL_TIMER_NOW();
	int r = fui_prepare(begin, end);

	if (r)
		return r;
	if (fui.nopts > FUI_EPL8_OPTS || fui.nopts > 8u) {
		fenykl_log_err(&fenykl_ui_log, "%u options, at most %u rows", fui.nopts,
			       FUI_EPL8_OPTS);
		return FENYKL_UI_EOPTS;
	}
	if (!(fenykl_rd8(FW_SECTION_LOADED) & FUI_SEC4))
		return FENYKL_UI_EAGAIN;
	if (!fui_build())
		return FENYKL_UI_ESTOCK;
	if (!fui_check())
		return FENYKL_UI_ESTOCK;
	r = fui_swap();
	if (r)
		return r;
	fui.installed = true;
	fenykl_log_info(&fenykl_ui_log, "installed: %u rows in tab E, %u in tab K, %u words",
			fui.ne, fui.nk, fui.done);
	fenykl_log_info(&fenykl_ui_log, "install took %u us",
			FENYKL_TIMER_ELAPSED(t0, FENYKL_TIMER_NOW()));
	return 0;
}

int fenykl_ui_remove(void)
{
	unsigned int left;

	if (!fui.installed)
		return FENYKL_UI_ENOTINST;
	fui_style_give_back("remove");
	left = fui_unwind();
	fui.installed = false;
	fenykl_log_info(&fenykl_ui_log, "removed, %u words left", left);
	return left ? FENYKL_UI_ESTOCK : 0;
}

void fenykl_ui_tick(void)
{
	if (!fui.installed)
		return;
	if (fui.style_key && (!fui.style_ticks || !--fui.style_ticks))
		fui_style_give_back("tick");
	for (unsigned int i = 0; i < fui.nopts; i++)
		if (fui_cell_put(&fui.t.vals[i], fui_value_desc(fui.opts[i], fui_value(fui.opts[i]))))
			fui.st.refreshes++;
	fui_tick_unsaved();
}
