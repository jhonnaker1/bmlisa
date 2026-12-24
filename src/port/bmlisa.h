/*
 * bmlisa.h - shared declarations for BMLisa's port of IDLE.
 *
 * This file is part of BMLisa, a bare metal Apple Lisa emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMLISA_PORT_H_
#define BMLISA_PORT_H_

#include <stddef.h>
#include <stdint.h>

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

/* USB HID usage codes (keyboard page) that BMLisa itself uses. */
enum {
	USAGE_A = 0x04,
	USAGE_RETURN = 0x28, USAGE_ESCAPE = 0x29, USAGE_BACKSPACE = 0x2a,
	USAGE_TAB = 0x2b, USAGE_SPACE = 0x2c, USAGE_CAPS_LOCK = 0x39,
	USAGE_F1 = 0x3a, USAGE_F4 = 0x3d, USAGE_F10 = 0x43, USAGE_F11 = 0x44,
	USAGE_F12 = 0x45,
	USAGE_PAUSE = 0x48, USAGE_HOME = 0x4a, USAGE_PAGEUP = 0x4b,
	USAGE_DELETE = 0x4c, USAGE_END = 0x4d, USAGE_PAGEDOWN = 0x4e,
	USAGE_RIGHT = 0x4f, USAGE_LEFT = 0x50, USAGE_DOWN = 0x51, USAGE_UP = 0x52,
	USAGE_KP_ENTER = 0x58, USAGE_POWER = 0x66,
	USAGE_LCTRL = 0xe0, USAGE_LSHIFT = 0xe1, USAGE_LALT = 0xe2,
	USAGE_RCTRL = 0xe4, USAGE_RSHIFT = 0xe5, USAGE_RALT = 0xe6
};

/* The Lisa has no function keys: F12 is BMLisa's menu, F10 the Lisa's
   power button. */
#define KEY_MENU   USAGE_F12
#define KEY_POWER  USAGE_F10

/* platform.c */
void bmlisa_main(void);
const char *bmlisa_sd_root(void);
/* NAME in the card's DIR folder ("" for the root). */
void bmlisa_card_path(char *path, size_t size, const char *dir, const char *name);
/* The emulator's frame buffer, for the on-screen display. */
uint16_t *bmlisa_framebuffer(int *pitch_px);
/* Shows the on-screen display's 640x460 area (TRUE) or the Lisa's screen
   (FALSE). */
void bmlisa_osd_view(int on);
/* The updater (src/update/) shows its screen, 640x480, in the frame buffer
   (TRUE), or is done. */
void bmlisa_updating(int on);
/* The Lisa's screen for a capture (lisa.h), or NULL while it is off. */
const uint8_t *bmlisa_capture_screen(void);
/* Called while a menu waits: keeps the files written out and runs network
   requests. */
void bmlisa_idle(void);
double bmlisa_refresh_rate(void);
int bmlisa_vsync_locked(void);
void bmlisa_video_settings_changed(void);
/* The display's resolution setting changed (the Pi 5). */
void bmlisa_display_mode_changed(void);
/* The models, the one running (-1 if there is no ROM), and choosing
   another (it starts again; kept in bmlisa.cfg). */
enum { BMLISA_LISA2, BMLISA_LISA1, BMLISA_MACHINES };
int bmlisa_machine(void);
const char *bmlisa_machine_name(int machine);
int bmlisa_machine_available(int machine);
/* Its name in the settings (machine=), and the model such a setting gives,
   by the ROMs there are (-1 for none). */
const char *bmlisa_machine_key(int machine);
int bmlisa_choose_machine(const char *setting);
void bmlisa_set_machine(int machine);
/* The screen's colours: white, green or amber on black (kept in
   bmlisa.cfg). */
enum { BMLISA_MONITORS = 3 };
int bmlisa_monitor(void);
const char *bmlisa_monitor_name(int monitor);
unsigned bmlisa_monitor_colour(void);     /* 0xRRGGBB */
void bmlisa_set_monitor(int monitor);
/* Speed: the Lisa's own 5 MHz, or as fast as the Pi can. */
int bmlisa_fast(void);
void bmlisa_set_fast(int fast);
/* The hard disk image, and choosing another (the Lisa starts again; kept
   in bmlisa.cfg). */
const char *bmlisa_hard_disk(void);
int bmlisa_set_hard_disk(const char *path);
/* The hard disk image a setting (harddisk=) gives; "" for none. */
void bmlisa_hard_disk_path(const char *setting, char *path, size_t size);
/* No hard disk (the ProFile unplugged) until another is chosen; "" is then
   the hard disk's name. */
void bmlisa_eject_hard_disk(void);
/* The same, but bmlisa.cfg keeps it (its USB stick was pulled out). */
void bmlisa_unplug_hard_disk(void);

/* usbsticks.c: the USB sticks as the folders USB:, USB2: and USB3: in the
   card's top folder. bmlisa_usb_path() writes the stick's own path for one
   in those folders ("/USB:/x.dc42" is "USB:/x.dc42") and returns the stick
   (0-2), or -1 for a path that isn't in them; bmlisa_usb_stick_of() is the
   stick a disk's path is on, or -1; bmlisa_usb_is_card_root() is whether a
   folder is the card's top one; bmlisa_usb_folder(i) the folder of the
   i-th stick plugged in, or NULL. bmlisa_check_usb_sticks(), once a
   second, ejects the disks on a stick pulled out. */
int bmlisa_usb_path(const char *path, char *out, size_t size);
int bmlisa_usb_stick_of(const char *path);
int bmlisa_usb_is_card_root(const char *path);
const char *bmlisa_usb_folder(int i);
void bmlisa_check_usb_sticks(void);
/* Puts a floppy image in drive DRIVE (0, or the Lisa 1's 1). */
int bmlisa_insert_floppy(const char *path, int drive);
const char *bmlisa_floppy(int drive);
void bmlisa_eject_floppy(int drive);
/* Reboot or power off, closing files first. */
void bmlisa_request_power(int power_off);
/* Boots the Lisa again, as switching it off and on does. */
void bmlisa_restart(void);
/* Starts the Lisa again with the running profile's disks and settings
   (profiles.c), after changing to one of the same model. */
void bmlisa_profile_changed(void);
/* The Lisa's power button (nothing while it is off). */
void bmlisa_power_button(void);
/* Web UI requests waiting to be done; menus close for them. */
int bmlisa_pending_requests(void);

/* keymap.c: USB HID usage to Lisa keyboard code, or -1. */
int bmlisa_usage_to_lisa(int usage);

/* menu.c */
void bmlisa_menu(void);

#endif /* BMLISA_PORT_H_ */
