/*
 * Internals of the settings rows on the PEN E-PL8 (lib/ui_epl8.c), included by ui_int.h in place of
 * the E-M10 II tab's tables: the state ui.c shares (opts, nopts, installed, the saved state, the
 * counters), the rows added to the end of Custom menu tab E (groups with FENYKL_UI_MENU_EXPOSURE)
 * and the tab "K. Fenykl" (every other group) on the borrowed tab id 0x8F1.
 */
#ifndef _FENYKL_UI_EPL8_INT_H
#define _FENYKL_UI_EPL8_INT_H

#define FUI_EPL8_OPTS FENYKL_UI_OPTS_MAX	/* option rows in both tabs together */
#define FUI_EPL8_CELLS 48u		/* their values together */
#define FUI_EPL8_STOCK_ROWS 15u		/* tab E's row records */
#define FUI_EPL8_STOCK_L1 10u		/* config 0x37's L1 records */
#define FUI_EPL8_VARIANTS 14u		/* the variants of every row-id and tab list, keys 0..13 */
#define FUI_EPL8_VARIANT_MAX 15u	/* the longest stock variant of list 0x44 */
#define FUI_EPL8_ID_LISTS 3u		/* distinct variant contents (stock: 2 with more than one row) */
#define FUI_EPL8_TABS 10u		/* stock Custom tabs A..J */
/* tab E: config 0x37 (2), its tab record (2), list 0x44's variants (2 each); tab K: the ModeCheck
   rule (1), config 0x40 (2), list 0x4D's variants (2 each), the tab record (4), the letter page (3),
   config 0x30 (4), list 0x3D's variants (2 each) */
#define FUI_NWORDS (4u + 2u * FUI_EPL8_VARIANTS + 14u + 4u * FUI_EPL8_VARIANTS)

struct fui_tables {
	struct fui_cell vals[FUI_EPL8_OPTS];
	struct fui_cell cells[FUI_EPL8_CELLS];
	/* tab E */
	struct fui_row rows[FUI_EPL8_STOCK_ROWS + FUI_EPL8_OPTS];
	struct fui_l1 l1[FUI_EPL8_STOCK_L1 + FUI_EPL8_OPTS];
	uint16_t ids[FUI_EPL8_ID_LISTS][FUI_EPL8_VARIANT_MAX + FUI_EPL8_OPTS];
	uint16_t nids[FUI_EPL8_ID_LISTS];
	unsigned int nlists;
	/* tab K */
	struct fui_row k_rows[FUI_EPL8_OPTS];
	struct fui_l1 k_l1[FUI_EPL8_OPTS];
	uint16_t k_ids[FUI_EPL8_OPTS];
	uint16_t tabs[FUI_EPL8_TABS + 1];
	struct fui_cell titles[FUI_EPL8_TABS + 1], helps[FUI_EPL8_TABS + 1];
	struct fui_rec c30_right[FUI_EPL8_TABS + 1], c30_ok[FUI_EPL8_TABS + 1];
};

/* A stock word the install swaps: stock -> ours. */
struct fui_word {
	uint32_t addr, stock, ours;
};

struct fui_state {
	const struct fenykl_cfg_opt *opts[FENYKL_UI_OPTS_MAX];
	unsigned int nopts;
	unsigned int ne, nk;		/* rows in tab E, in tab K */
	bool installed;
	uint32_t fails_at_open;
	volatile bool unsaved;

	/* the open option list (GUI task) */
	unsigned int row;
	uint32_t pk;
	unsigned int cap;
	/* the borrowed style entry: keyed to an option row while its list opens (GUI task), put back
	   by the picker's OK or MENU or by fenykl_ui_tick after FUI_STYLE_HOLD_TICKS */
	volatile uint32_t style_key;	/* 0: stock */
	volatile uint32_t style_ticks;

	unsigned int nwords, done;
	struct fui_word w[FUI_NWORDS];
	struct fui_tables t;
	volatile struct fenykl_ui_stats st;
};

#endif
