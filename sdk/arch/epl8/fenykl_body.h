/* PEN E-PL8 part of include/body.h: the lens and afgrid groups and partial GUI predicates on the 1.1
   firmware's data (firmware.toml, Lens, GUI widget toolkit, AF statistics read path; sdk/docs/epl8.md
   7, 8, 9).
   GUI: the E-PL8's GUI state machine words are not traced. The predicates read the panel object on
   screen instead (data.gui_app + 0x19C, first word its class vtable): live view = the still
   live-view info panel's class. Playback and the main menu are not recognised (false). */
#ifndef FENYKL_BODY_TARGET_H
#define FENYKL_BODY_TARGET_H

#define FBODY_APP_PANEL 0x19Cu		/* gui_app: the panel object on screen */
#define FBODY_VT_LV_INFO 0x7E58D190u	/* the live-view info panel class (type 0x600A, id 10) */
#define FBODY_GUI_LV 0x0108u		/* fenykl_gui_state's value for it: the E-M10 II's {1, 8} */

static inline uint32_t fbody_panel_vt(void)
{
	uint32_t app = fenykl_rd32(FW_GUI_APP), p;

	if (!fenykl_dram_ptr(app, 4))
		return 0;
	p = fenykl_rd32(app + FBODY_APP_PANEL);
	return fenykl_dram_ptr(p, 4) ? fenykl_rd32(p) : 0;
}

/* FBODY_GUI_LV in live view, else the low half of the panel class (logs only), 0 without one. */
static inline uint16_t fenykl_gui_state(void)
{
	uint32_t vt = fbody_panel_vt();

	return vt == FBODY_VT_LV_INFO ? FBODY_GUI_LV : (uint16_t)vt;
}

static inline bool fenykl_gui_live_view(void)
{
	return fbody_panel_vt() == FBODY_VT_LV_INFO;
}

static inline bool fenykl_gui_playback(void)
{
	return false;
}

static inline bool fenykl_gui_menu(void)
{
	return false;
}

#if FENYKL_HAS_LENS
#define FBODY_AE_AV 0x0Au		/* data.ae_still: s16 av, APEX x 256 */
#define FBODY_AE_FOCAL 0x20u		/* data.ae_still: u32 focal length mm, 35 mm equivalent (logs) */

static inline bool fenykl_lens_attached(void)
{
	return fenykl_rd16(FW_LENS_ATTACHED) != 0;
}

static inline uint32_t fenykl_lens_focus_mm(void)
{
	return fenykl_rd32(FW_LENS_OBJ_DST);
}

static inline uint32_t fenykl_lens_focal_mm(void)
{
	return fw_lens_focal_length_now() & 0xFFFFu;
}

/* The exposure calculation's aperture: the shooting Av in P, A, S and M (0 below f/1.0). */
static inline uint32_t fenykl_lens_av(void)
{
	int32_t av = (int16_t)fenykl_rd16((uint32_t)FENYKL_UNCACHED(FW_AE_STILL + FBODY_AE_AV));

	return av > 0 ? (uint32_t)av : 0u;
}

/* The lens's open aperture at the current zoom, APEX x 256 (sdk/docs/epl8.md 7; logs only). */
static inline uint32_t fenykl_lens_iris_av(void)
{
	return fenykl_rd16(FW_AV_EFFECT);
}
#endif

#if FENYKL_HAS_AFGRID
/* The registry word holding a property's object: the lookup 0x7D9C6128's entry, the override
   table's while it is in use and its object is non-zero (firmware.toml prop_table). */
static inline uint32_t fbody_prop_slot(unsigned int prop)
{
	uint32_t entry = 8u * (prop >> 4) + 4u;

	if (fenykl_rd16(FW_PROP_OVERRIDE_VALID) && fenykl_rd32(FW_PROP_OVERRIDE + entry))
		return FW_PROP_OVERRIDE + entry;
	return FW_PROP_TABLE + entry;
}

/* A property's object, 0 if unregistered: the core-view map is the identity on CPU0. */
static inline uint32_t fbody_prop_obj(unsigned int prop)
{
	return fenykl_rd32(fbody_prop_slot(prop));
}

#define FBODY_TF_MODE 0x06u		/* take_focus u8 mode_focus: 0 S-AF and S-AF+MF, 1 MF, 2 C-AF */
#define FBODY_TF_MF 1u
#define FBODY_PROP_AREA 0x84D1u		/* u8 AF area mode */
#define FBODY_PROP_TARGET 0x88B2u	/* u16 AF target index, 9 per row (0x7DB70C22 uses its low byte) */
#define FBODY_AREA_ALL 2u		/* the E-PL3's value, not seen on this body */
#define FBODY_TARGETS 81u

static inline uint32_t fbody_tf(void)
{
	return fenykl_rd32(FW_TAKE_FOCUS_PTR);
}

static inline bool fenykl_af_mf(void)
{
	uint32_t tf = fbody_tf();

	return fenykl_dram_ptr(tf, 1) && fenykl_rd8(tf + FBODY_TF_MODE) == FBODY_TF_MF;
}

/* The shutter button state is not traced on this body. */
static inline bool fenykl_af_half(void)
{
	return false;
}

static inline int fenykl_af_target_area(void)
{
	uint32_t p = fbody_prop_obj(FBODY_PROP_TARGET), t;

	if (!fenykl_dram_ptr(p, 2))
		return FENYKL_AF_AREA_NONE;
	t = fenykl_rd16(p);
	if (t < FBODY_TARGETS && fenykl_rd8(FW_TAKE_FCS_AF_MODE2FCS + 2 * t + 1) == 1)
		return (int)fenykl_rd8(FW_TAKE_FCS_AF_MODE2FCS + 2 * t);
	return FENYKL_AF_AREA_NONE;
}

static inline bool fenykl_af_all_targets(void)
{
	uint32_t p = fbody_prop_obj(FBODY_PROP_AREA);

	return fenykl_dram_ptr(p, 1) && fenykl_rd8(p) == FBODY_AREA_ALL;
}

/* fcs's fc buffer, a fixed region the firmware never frees. No HPF3 cut-off word: cut3 0. */
static inline bool fenykl_af_grid(struct fenykl_af_grid *g)
{
	uint32_t buf = fenykl_rd32(FW_FCS_FC_BUF);

	if (!fenykl_dram_ptr(buf, 4))
		return false;
	g->buf = (const volatile uint32_t *)FENYKL_UNCACHED(buf);
	g->chan_words = fenykl_rd32(FW_FCS_AREA_SIZE);
	g->cols = (uint8_t)fenykl_rd8(FW_FCS_COLS);
	g->rows = (uint8_t)fenykl_rd8(FW_FCS_ROWS);
	g->pattern = (uint8_t)fenykl_rd8(FW_FCS_PATTERN);
	g->cut3 = 0;
	return true;
}
#endif

#endif
