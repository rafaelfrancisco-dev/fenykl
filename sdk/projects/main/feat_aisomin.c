/*
 * main: Auto ISO minimum shutter speed, PEN E-PL8 1.1 (capability aisomin;
 * sdk/docs/epl8.md 5). The still-exposure function 0x7DEA1C2B.. computes the shutter floor of P/A with
 * Auto ISO (still struct +0x32, 1/256 EV) at 0x7DEA1E3F..0x7DEA1E84:
 *     d0 = focal-length rule; if (d0 < 1280) d0 = 1280;     cmp/mov imm16 at 0x7DEA1E54 / 0x7DEA1E59
 *     d0 = clamp(d0, mode+0x18, mode+0x10);                  [1536, 2048] on the body
 * A floor at or above 1536 (1/64 s) replaces both immediates; a slower one also turns the bge at
 * 0x7DEA1E56 into two NOPs and the lower clamp's bge at 0x7DEA1E6F into a bra, so tv_th is the value.
 * "Stock" or the mod off patches nothing. Patches through fenykl_code_patch (checked bytes, uncached
 * write, CPU0 I-cache invalidate); every state is a floor or a fixed value. Lasts until power-off.
 * Options: "Min shutter" at the end of Custom menu E (FENYKL_UI_MENU_EXPOSURE), "Auto ISO min" in the
 * Fenykl tab. No HUD, no tick: main starts it before the HUD.
 */
#include "main.h"
#include <ui.h>

#define CMP_IMM 0x7DEA1E54u	/* imm16 of `fa c9 00 05` cmp 1280,d1 at 0x7DEA1E52 */
#define MOV_IMM 0x7DEA1E59u	/* imm16 of `2c 00 05` mov 1280,d0 at 0x7DEA1E58 */
#define BGE_AT 0x7DEA1E56u	/* `c2 05` bge 0x7DEA1E5B; `cb cb` = two NOPs */
#define LO_AT 0x7DEA1E6Fu	/* `c2 11` bge 0x7DEA1E80; `ca 11` = bra */
#define TV_STOCK 1280		/* 1/32 s, the stock immediate */
#define TV_FIXED_BELOW 1536	/* the stock lower bound mode+0x18 */

static FENYKL_LOG_MODULE(feat_ai_log, "aisomin", FENYKL_LOG_INFO);

/* 256 * log2(1/t) */
static const char *const feat_ai_names[] = { "Stock", "1/4", "1/5", "1/6", "1/8", "1/10", "1/15",
					     "1/20", "1/30", "1/40", "1/50", "1/60", "1/80",
					     "1/100", "1/125", "1/160", "1/200", "1/250" };
static const int16_t feat_ai_tv[] = { TV_STOCK, 512, 594, 662, 768, 850, 1000, 1106, 1256, 1362,
				      1445, 1512, 1618, 1701, 1783, 1874, 1957, 2039 };
_Static_assert(sizeof(feat_ai_names) / sizeof(feat_ai_names[0]) ==
		       sizeof(feat_ai_tv) / sizeof(feat_ai_tv[0]), "one floor per name");

static int16_t feat_ai_applied = TV_STOCK;	/* the floor in the code now */
static bool feat_ai_fixed;			/* the bge and the lower clamp patched */

static void feat_ai_apply(const struct fenykl_cfg_opt *o, int32_t old);

static FENYKL_CFG_GROUP_IN(feat_ai_grp, "Auto ISO P/A", 1, FENYKL_UI_MENU_EXPOSURE);
FENYKL_CFG_ENUM(feat_ai_min, "aisomin.min", "Min shutter", &feat_ai_grp, 0, feat_ai_names,
		.on_change = feat_ai_apply);
FENYKL_CFG_BOOL(feat_ai_on, "aisomin.on", "Auto ISO min", &main_grp_mods, 1,
		.on_change = feat_ai_apply);

static void feat_ai_imm(int16_t tv, uint8_t out[2])
{
	out[0] = (uint8_t)tv;
	out[1] = (uint8_t)((uint16_t)tv >> 8);
}

/* Moves both immediates from the applied floor to tv; never leaves one of them changed alone. */
static int feat_ai_set_imm(int16_t tv)
{
	int16_t was = feat_ai_applied;
	uint8_t from[2], to[2];
	int r1, r2 = 0;

	if (tv == was)
		return 0;
	feat_ai_imm(was, from);
	feat_ai_imm(tv, to);
	r1 = fenykl_code_patch(CMP_IMM, from, to, 2);
	if (!r1) {
		r2 = fenykl_code_patch(MOV_IMM, from, to, 2);
		if (r2)
			fenykl_code_patch(CMP_IMM, to, from, 2);
	}
	if (!r1 && !r2)
		feat_ai_applied = tv;
	if (r1 || r2)
		fenykl_log_err(&feat_ai_log, "floor %d -> %d: cmp %d, mov %d", was, tv, r1, r2);
	else
		fenykl_log_info(&feat_ai_log, "floor %d -> %d", was, tv);
	return r1 ? r1 : r2;
}

static int feat_ai_set_fixed(bool fixed)
{
	static const uint8_t bge[2] = { 0xC2, 0x05 }, nops[2] = { 0xCB, 0xCB };
	static const uint8_t lo_bge[2] = { 0xC2, 0x11 }, lo_bra[2] = { 0xCA, 0x11 };
	int r1, r2 = 0;

	if (fixed == feat_ai_fixed)
		return 0;
	r1 = fenykl_code_patch(BGE_AT, fixed ? bge : nops, fixed ? nops : bge, 2);
	if (!r1) {
		r2 = fenykl_code_patch(LO_AT, fixed ? lo_bge : lo_bra, fixed ? lo_bra : lo_bge, 2);
		if (r2)
			fenykl_code_patch(BGE_AT, fixed ? nops : bge, fixed ? bge : nops, 2);
	}
	if (!r1 && !r2)
		feat_ai_fixed = fixed;
	if (r1 || r2)
		fenykl_log_err(&feat_ai_log, "fixed %d: %d %d", fixed, r1, r2);
	return r1 ? r1 : r2;
}

/* The value goes in before a fixed mode starts, and a fixed mode ends before the value changes. */
static void feat_ai_set_floor(int16_t tv)
{
	bool fixed = tv != TV_STOCK && tv < TV_FIXED_BELOW;

	if (!fixed)
		feat_ai_set_fixed(false);
	feat_ai_set_imm(tv);
	if (fixed && feat_ai_applied == tv)
		feat_ai_set_fixed(true);
}

static void feat_ai_apply(const struct fenykl_cfg_opt *o, int32_t old)
{
	(void)o;
	(void)old;
	if (!feat_ai_on)
		feat_ai_set_floor(TV_STOCK);
	else if (feat_ai_min >= 0 &&
		 (uint32_t)feat_ai_min < sizeof(feat_ai_tv) / sizeof(feat_ai_tv[0]))
		feat_ai_set_floor(feat_ai_tv[feat_ai_min]);
}

void main_aisomin_start(void)
{
	feat_ai_apply(NULL, 0);
}

void main_aisomin_set_level(unsigned int level)
{
	fenykl_log_set_level(&feat_ai_log, level);
}
