/* USB and card state for the PEN E-PL8 (sdk/README.md, Startup and USB boots). */
#include <fenykl.h>

/* Key "UsbC" (key name table 0x7DB10000..: code 0x400). Usr1 0x7DACAC90 reads it next to the
   power-on factor checks and treats 0 as the cable, as on the E-M10 II (0 active, 1 inactive). The
   values are not measured on this body. */
#define FENYKL_EPL8_KEY_USB 0x400u

/* The loader runs a payload only on a power-button boot (power-on factor 12): a boot started by the
   cable (factor 0x400) never gets here. */
int fenykl_usb_attached(void)
{
	return 0;
}

/* Any value but 1 (0, or 0xFFFF for an unknown code) counts as a cable. */
bool fenykl_usb_cable_present(void)
{
	return fw_ui_key_get_state(FENYKL_EPL8_KEY_USB) != 1;
}

/* Ready rule: FAT mounted and no DCF mount running, read from the two words that
   fileif_get_media_status(0) turns into 0x100 and 0x4000 (0x7DE705BE, 0x7DE6A33B). The function
   itself is not called: from the FENYKL task it restarts the camera (seen on the body, not explained). */
bool fenykl_card_mounted(void)
{
	return fenykl_rd16(FW_FAT_MOUNTED) == 1 && !(fenykl_rd16(FW_DCF_MOUNT_RUNNING) & 1u);
}
