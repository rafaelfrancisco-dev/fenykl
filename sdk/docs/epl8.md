# PEN E-PL8 port (`sdk/arch/epl8`, `sdk/arch/epl8x`)

Olympus PEN E-PL8 (E126), body firmware 1.1, the only public version
(`OLY_E_126_1100_0000_0000.BIN`, sha256 `923aab3d…daeeb`, `sdk/arch/epl8/target.toml [stock]`).
Every firmware address is in `sdk/arch/epl8/firmware.toml` with the code that proves it; this file
gives the overview, the reasoning that does not fit a note, and what was tested on a body. Addresses
are run addresses of block 0. "On the body" means a run on the camera with the result in the log.

## 1. Status

On the body (one camera, Lumix G 12-32 lens): the loader, the two-stage load, the Custom menu rows
(tab E and tab K), the Auto ISO minimum shutter speed, focus distance and depth of field. Built but
not yet run on the body: the focus meter (section 9).

Card root on an E-PL8 with the loader flashed:

| file | what |
|---|---|
| `FENYKL.BIN` | `sdk/projects/xboot` built for `epl8`: the stage 1 (section 4) |
| `FENYKLX.BIN` | `sdk/projects/main` built for `epl8x`: the plugin |
| `FENYKLX.TST` | optional: an `epl8x` test build, run once and deleted (as `FENYKL.TST` is for the loader) |
| `FENYKL.CF0/CF1`, `FENYKL.LOG` | settings and log, as on the E-M10 II |

The log is quiet on this body: warnings and errors only, and the file is not touched until one is
logged. The tab K row "Debug log" turns on every record.

## 2. Firmware

- Block 0 (main code) runs at **0x7D971020**, the E-M10 I generation layout (E-M10 II/PEN-F code runs
  at 0x60021020): none of the E-M10 II addresses apply, but most code has the same shape.
- The entry copies its sections from flash itself; table 0x7D9769F4 {end, start, flash, dst} x 7.
  sec4 0x7DFB0000..0x7E691800 holds the GUI and menu code and tables (loaded by Usr4, ~2 s after
  power-on), sec5 starts at 0x7E700000.
- Kernel = the E-M10 II v1.4 kernel at +0x1D950000 (checked function by function).
- `.data` is copied from flash 0x4049F000 to 0x6048A540 at the entry; data addresses 0x60../0xA0..
  (cached/uncached alias: `(a & 0x3FFFFFFF) | 0x80000000`).

## 3. Loader and memory

The card update (OK held at power-on, `DCOLYMP/E1269999.BIN`) works as on the E-M10 II and was
confirmed on the body with the unmodified stock image before anything was flashed: it is the
recovery path. The updater checks the container checksum and the header (model 0x1260), no
signature, no version check.

`fenykl patch apply epl8/fenykl-loader` changes only the stub 0x7D9B7E00..0x7D9B8000 (0xFF padding
the entry copies at reset) and the hook 0x7DACB7F8 (end of Usr3, after it starts USTART4). The stub
loads only on a power-button start (power-on factor 12), waits for sections 1..4, and starts the
FENYKL task at priority 11 with a kernel-allocated stack.

**The watch unit.** The boot code 0x7D9D0983 programs the unit at 0x99700000 from 0x7DA50D68; its
second group makes **0x7D951400..0x7EA49FFF (the whole main code, gaps and padding included)
no-write through the cached alias**. Writes through the uncached alias 0xBD../0xBE.. are not
watched (the boot code itself writes code that way). Every write of an early loader to a cached
address there restarted the camera at once (a stack at 0x7E6FC000, a file read to 0x7E692000 or to
0x7D9B0010), every image that did not write there booted normally (six diagnostic loaders). So:
code patches, sec4 table writes and slot swaps go through `FENYKL_UNCACHED` (`hooks.c`,
`lib/ui_epl8.c`, `lib/slots.c` with `FENYKL_SLOT_UNCACHED`), and plugins are linked at uncached
addresses.

**Payload area (`epl8`).** LOAD 0xBD9B0010, max 0x7DF0 bytes including `.bss`: the uncached alias of
that padding, which the stub runs from on every boot. Small: the log ring, the cfg buffer and the
row count are reduced (`fenykl_target.h`, only for this region).

**Card ready.** `fileif_get_media_status(0)` from the FENYKL task was suspected after two
diagnostic runs (both were later explained by the watch unit); the loader and `usb.c` read the two
words it is made of instead (`fat_mounted[0]` 0xA0AF1528 == 1, DCF mount word 0xA0AF1004 bit 0
clear), which works on the body.

## 4. Big region and the two-stage load (`epl8x`)

The gap sec4 -> sec5, 0x7E691800..0x7E700000, is used through its uncached alias: target `epl8x`
(`base = "epl8"`), load 0xBE692000, max 0x6E000 bytes. Evidence: no decoded instruction operand
points into it (cached or uncached), and a probe plugin on the body found it all 0xFF at boot,
unchanged over 20 read passes, and a fill pattern intact over 40 passes (~3.5 min of use).

The flashed loader reads only the small area, so `sdk/projects/xboot` (an `epl8` plugin) loads the
big one: `C:\FENYKLX.TST` (read, deleted, checked gone, then checked) or `C:\FENYKLX.BIN`, the
loader's checks (FNL2, model `E-PL8X`, load, size, entry, word sum), D-cache flush, then the entry
with D0 = load and D1 = size. It logs only on a problem. The flashed loader rejects `E-PL8X` images,
so a big build put in `FENYKL.BIN` by mistake does not run.

Build tool: a target.toml with `base = "<camera>"` takes the base's runtime, firmware.toml and
headers with its own load, size, model, capabilities and link.ld; files get `FENYKL_TARGET_<base>`
and `FENYKL_VARIANT_<name>`.

## 5. Auto ISO minimum shutter speed (`projects/main/feat_aisomin.c`)

The still-exposure function 0x7DEA1C2B computes the shutter floor of P/A with Auto ISO (`tv_th`,
still struct +0x32, 1/256 EV) at 0x7DEA1E3F..0x7DEA1E84: a focal-length rule, at least 1280
(1/32 s), then clamped to [mode+0x18, mode+0x10] = [1536, 2048]. So the stock floor is 1/64 s
("1/60") on every lens. It is a floor only: at the Auto ISO upper limit the shutter goes slower
(read-only probe logs; the same with no card in the camera).

The mod patches the two imm16 (0x7DEA1E54, 0x7DEA1E59) for floors at or above 1536; for slower
ones it also NOPs the `bge` at 0x7DEA1E56 and turns the lower clamp's `bge` at 0x7DEA1E6F into
`bra`, so `tv_th` is the value. "Stock" patches nothing. On the body: P and A hold the set floor
while ISO is below its limit (1/10 set: 1/9.7..1/12.6 s, the 1/3 EV ISO steps). Hooks were not used:
the callers pass stack temporaries.

## 6. Settings rows (`lib/ui_epl8.c`)

The Custom menu has the E-M10 II's table layout at other addresses (all in sec4, so every write is
uncached). Groups declared with `FENYKL_CFG_GROUP_IN(..., FENYKL_UI_MENU_EXPOSURE)` get rows at the
end of tab E (Exp/ISO, 0x84A, config 0x37, row list 0x44); the others go to tab **K. Fenykl**, which
borrows tab id 0x8F1 (Accessory Port C, not shown otherwise) as the E-M10 II does, through the
letter page record 0x7E6382C4, config 0x30, list 0x3D and the tab's config 0x40 / list 0x4D. Unlike
the E-M10 II, 0x8F1 has a ModeCheck rule (322, "no accessory"): install re-keys it to the unused id
0xF40. Rows edit through the L1 record callback, the picker borrowed from setting 0x1AD and row
style 62 lent for the open. Up to 8 rows in the big region. On the body: both tabs, values saved.

## 7. Lens (body.h lens group)

Same lens code as the E-M10 II: `lens_info_get` 0x7DA8DD47, attach word 0xA0A9B874, record
0xA0A9BB00 (distance at +0xC, raw x 5 or -1 for infinity), `lens_focal_length_now` 0x7DAAFC66.
The shooting Av is the AE struct copy 0x6078903C + 0xA (APEX x 256). On the body (12-32 mm):
distance 200..335 mm near and 2.3..2.75 m far, infinity at each AF start, focal 12..32, Av f/3.5..
f/22 in A; depth of field at f/3.5, 12 mm: hyperfocal 2744 mm.

## 8. HUD (`lib/hud_epl8.c`)

`lib/hud_em10ii.c` on this body's toolkit (firmware.toml "GUI widget toolkit"): image widgets on the
still live-view info panel (type 0x600A, class vtable 0x7E58D190), the ISO record's style (id 0x8D),
the stock digit images (ids as on the E-M10 II). Not traced: the GUI state machine, the INFO screen
property, the display device, the layer mask, the OSD palette and the GUI heap. So
`fenykl_gui_live_view` means "the info panel is on screen", the HUD shows on every INFO screen of
the still live view (the image-only one too), only in white, and playback/menu are never reported.
On the body: focus distance and depth of field draw and update.

## 9. Focus meter (body.h afgrid group)

The E-M10 II meter has two sources: fcs's own statistics in S-AF/C-AF (read-only) and in MF the own
contrast client (`lib/afc.c`, capability `afc`: cam_request, interrupt callbacks). body.h now splits
them: `afgrid` (statistics and AF settings) and `afc` (the driver protocol). The E-PL8 has `afgrid`
only, so the bar is hidden in MF.

Found from fcs's debug dumps and its statistics copy loop 0x7DD49FC0: pattern 0x60742129, cols
0x6074212A, rows 0x6074212B, channel stride 0x6074223C (rows x 16), fc buffer pointer 0x60743D54 ->
0xBA16BDC0 (a fixed region, never freed); take_focus 0xA0AB26E4 (+6 mode_focus, the E-M10 II
layout); the 81-target table af_frame_mode2fcs 0xA0AB2889; the property registry as on the E-M10 II
(table 0xA0A84428, override 0xA0A8C428), from which the firmware reads the AF target 0x88B2 and the
area mode 0x84D1. Not found: the half-press byte (`fenykl_af_half` is false: after an S-AF lock the
last bar stays 3 s), the HPF3 cut-off (logs only). The cell images and the unlit palette index are
the E-M10 II's; the scale is the E-M10 II's calibration. Not run on the body yet.

## 10. Not traced

GUI state machine, INFO screen, OSD palette and layers (section 8); the shutter half-press; a
low-battery gate for the loader; the watchdog's tolerance of a busy priority-11 task; the timer
rate (taken as the E-M10 II's 1 MHz); which core runs the exposure code (the patch invalidates
CPU0's I-cache only, and works). No CPU1 runtime, no screenshot, battery, pre-capture or Button
Function entries on this body.
