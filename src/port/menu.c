/*
 * BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
 * Copyright (C) 2026 aminch <https://github.com/aminch>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Modified for BMApple2 and BMLisa.
 *
 * menu.c - the BMLisa menu.
 *
 * F12, a gamepad's Home button or Select+Start open it: the Lisa's disks,
 * its power button, speed and model, the profiles (profiles.c), and BMLisa's
 * settings (video, network, power). Settings are saved in bmlisa.cfg and used
 * again at the next boot.
 *
 * From BMApple2's menu.c.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../host.h"
#include "bmlisa.h"
#include "lisa.h"
#include "osd.h"
#include "profiles.h"

#ifndef BMLISA_VERSION
#define BMLISA_VERSION "dev"
#endif

#define WPA_CONFIG "wpa_supplicant.conf"

/* Something changed that only takes effect after a reboot. */
static int reboot_needed;

/* ---- Settings ---------------------------------------------------------- */

static void save_setting(const char *name, const char *value)
{
	if (!host_option_set(name, value) || !host_options_save())
		osd_message("Cannot save bmlisa.cfg", TRUE);
}

static void save_setting_int(const char *name, int value)
{
	char text[16];
	snprintf(text, sizeof(text), "%d", value);
	save_setting(name, text);
}

static int setting_on(const char *name, int default_value)
{
	const char *value = host_option(name, NULL);
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "yes") == 0
	    || strcmp(value, "true") == 0 || strcmp(value, "on") == 0;
}

static unsigned check(int on)
{
	return OSD_ITEM_CHECK | (on ? OSD_ITEM_CHECKED : 0);
}

static void power(int off)
{
	bmlisa_request_power(off);
	bmlisa_idle();
}

/* ---- Disks ---------------------------------------------------------------- */

/* Where the file browser starts: the disks folder, then where the last
   disk was chosen. */
static char browse_dir[256];

static void start_browsing(void)
{
	const char *root = bmlisa_sd_root();
	size_t len = strlen(root);
	if (browse_dir[0] == '\0')
		snprintf(browse_dir, sizeof browse_dir, "%s%sdisks", root,
		         len > 0 && root[len - 1] == '/' ? "" : "/");
}

/* The file's name, without its folder. */
static const char *base_name(const char *path)
{
	const char *slash = path != NULL ? strrchr(path, '/') : NULL;
	return slash != NULL ? slash + 1 : path;
}

/* With a disk in: insert another, or eject it. Returns 0 to choose
   another, 1 if it was ejected, -1 if nothing was chosen. */
static int insert_or_eject(const char *title, const char *eject)
{
	const char *choices[] = {"Insert Another...", eject, NULL};
	int i = osd_choose(title, choices, 0);
	return i < 0 ? -1 : i;
}

static int choose_floppy(int drive)
{
	static const char *const exts[] = {"dc42", "image", "img", "dsk", "dc", NULL};
	char path[512];
	if (bmlisa_floppy(drive) != NULL) {
		int i = insert_or_eject(drive == 1 ? "Lower Floppy" : "Floppy", "Eject");
		if (i < 0)
			return FALSE;
		if (i == 1) {
			bmlisa_eject_floppy(drive);
			return TRUE;
		}
	}
	start_browsing();
	if (!osd_browse("Floppy Disk Image", browse_dir, sizeof browse_dir, exts, path, sizeof path))
		return FALSE;
	if (!bmlisa_insert_floppy(path, drive)) {
		osd_message("That isn't a floppy image the Lisa can read (Disk Copy 4.2).", TRUE);
		return FALSE;
	}
	return TRUE;
}

static int choose_hard_disk(void)
{
	char path[512];
	if (bmlisa_hard_disk()[0] != '\0') {
		int i = insert_or_eject("Hard Disk", "Eject (unplug the ProFile)");
		if (i < 0)
			return FALSE;
		if (i == 1) {
			if (osd_confirm("Eject the Hard Disk",
			                "Shut the Lisa down first, or what isn't saved is lost. Eject it?"))
				bmlisa_eject_hard_disk();
			return TRUE;
		}
	}
	start_browsing();
	if (!osd_browse("Hard Disk Image", browse_dir, sizeof browse_dir, NULL, path, sizeof path))
		return FALSE;
	if (!bmlisa_set_hard_disk(path)) {
		osd_message("That isn't a ProFile hard disk image (raw, or LisaEm's .dc42).", TRUE);
		return FALSE;
	}
	return TRUE;
}

/* The floppy the Lisa starts with: the one that is in, or none. */
static void choose_first_floppy(void)
{
	const char *in = bmlisa_floppy(0);
	char text[OSD_COLS + 1];
	const char *choices[] = {"None", text, NULL};
	int i;
	if (in == NULL) {
		if (bmlisa_option("floppy", "")[0] == '\0') {
			osd_message("Put the floppy in first: it can then be kept here.", TRUE);
			return;
		}
		choices[1] = NULL;
	} else
		snprintf(text, sizeof text, "The one in: %s", base_name(in));
	i = osd_choose("Floppy at Start", choices, 0);
	if (i >= 0 && !bmlisa_option_save("floppy", i == 0 ? "" : in))
		osd_message("Cannot save bmlisa.cfg", TRUE);
}

/* ---- Video -------------------------------------------------------------- */

static const char *vsync_mode(void)
{
	const char *mode = host_option("vsync", "auto");
	if (strcmp(mode, "on") == 0 || strcmp(mode, "1") == 0)
		return "On";
	if (strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0)
		return "Off";
	return bmlisa_vsync_locked() ? "Auto (locked)" : "Auto (timer)";
}

/* The picture's height as a percentage of the screen's (the scale option):
   less for a TV that cuts off the edges (overscan). From BMCoco. */
static int screen_size(void)
{
	double scale = host_option_double("scale", 1.0);
	if (scale <= 0.1 || scale > 1.0)
		scale = 1.0;
	return (int) (scale * 100.0 + 0.5);
}

static void choose_screen_size(void)
{
	static const char *const choices[] = {
		"100%: fill the screen", "95%", "90%", "85%", "80%", NULL
	};
	static const int sizes[] = {100, 95, 90, 85, 80};
	int size = screen_size(), current = 0, k, i;
	char text[16];
	for (k = 1; k < 5; k++) {
		int d = sizes[k] - size, best = sizes[current] - size;
		if ((d < 0 ? -d : d) < (best < 0 ? -best : best))
			current = k;
	}
	i = osd_choose("Screen Size", choices, current);
	if (i < 0)
		return;
	snprintf(text, sizeof text, "%d.%02d", sizes[i] / 100, sizes[i] % 100);
	save_setting("scale", text);
	bmlisa_video_settings_changed();
}

static void video_menu(void)
{
	enum { V_MONITOR, V_SIZE, V_VSYNC, V_RESOLUTION, V_SHADER, V_CURVATURE, V_SMOOTH };
	/* The Pi 5 only: its firmware ignores hdmi_mode (from BMA800XL). */
	static const char *const resolutions[] = {"auto", "1920x1080", "1280x720", NULL};
	static const char *const resolution_names[] = {"Auto", "1920x1080", "1280x720", NULL};
	int sel = 0;
	for (;;) {
		const char *res = host_option("resolution", "auto");
		int res_index = 0, n_items, k;
		char size_text[8];
		snprintf(size_text, sizeof size_text, "%d%%", screen_size());
		for (k = 0; resolutions[k] != NULL; k++)
			if (strcmp(res, resolutions[k]) == 0)
				res_index = k;
		struct osd_item items[] = {
			{"Monitor", bmlisa_monitor_name(bmlisa_monitor()), OSD_ITEM_SUBMENU, V_MONITOR},
			{"Screen Size", size_text, OSD_ITEM_SUBMENU, V_SIZE},
			{"Frame Lock", vsync_mode(), OSD_ITEM_SUBMENU, V_VSYNC},
			{"Resolution", resolution_names[res_index], OSD_ITEM_SUBMENU, V_RESOLUTION},
			{"CRT Effect (reboot)", NULL, check(setting_on("crt_shader", FALSE)), V_SHADER},
			{"CRT Curvature (reboot)", NULL, check(setting_on("crt_curvature", FALSE)), V_CURVATURE},
			{"Smooth Scaling (reboot)", NULL, check(setting_on("smooth", FALSE)), V_SMOOTH},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"If your TV cuts off the edges, make", NULL, OSD_ITEM_LABEL, -1},
			{"the Screen Size smaller.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen, i;
		n_items = sizeof(items) / sizeof(items[0]);
		if (!host_display_resolution_choice()) {
			/* Resolution is only for the Pi 5 (with video_driver=kms). */
			for (k = 3; k < n_items - 1; k++)
				items[k] = items[k + 1];
			n_items--;
		}
		chosen = osd_menu("Video", items, n_items, &sel);
		switch (chosen) {
		case V_SIZE:
			choose_screen_size();
			break;
		case V_RESOLUTION:
			i = osd_choose("Resolution", resolution_names, res_index);
			if (i >= 0 && i != res_index) {
				save_setting("resolution", resolutions[i]);
				bmlisa_display_mode_changed();
			}
			break;
		case V_CURVATURE:
			save_setting("crt_curvature", setting_on("crt_curvature", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_MONITOR: {
			const char *names[BMLISA_MONITORS + 1];
			int m;
			for (m = 0; m < BMLISA_MONITORS; m++)
				names[m] = bmlisa_monitor_name(m);
			names[BMLISA_MONITORS] = NULL;
			m = osd_choose("Monitor", names, bmlisa_monitor());
			if (m >= 0)
				bmlisa_set_monitor(m);
			break;
		}
		case V_VSYNC: {
			static const char *const choices[] = {
				"Automatic", "On: follow the display", "Off: keep exact time", NULL
			};
			static const char *const values[] = {"auto", "on", "off"};
			const char *mode = host_option("vsync", "auto");
			int current = strcmp(mode, "on") == 0 ? 1 : strcmp(mode, "off") == 0 ? 2 : 0;
			i = osd_choose("Frame Lock", choices, current);
			if (i >= 0) {
				save_setting("vsync", values[i]);
				bmlisa_video_settings_changed();
			}
			break;
		}
		case V_SHADER:
			save_setting("crt_shader", setting_on("crt_shader", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_SMOOTH:
			save_setting("smooth", setting_on("smooth", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		default:
			return;
		}
	}
}

/* ---- Network --------------------------------------------------------------- */

/* The time zones offered: every whole hour from UTC-12 to UTC+14, and the
   zones a half or three quarters of an hour off (Newfoundland, India,
   Nepal, Myanmar, central Australia, the Chatham Islands...), in minutes
   east of UTC (the timezone option). */
static const int time_zones[] = {
	-720, -660, -600, -570, -540, -480, -420, -360, -300, -240, -210, -180,
	-120, -60, 0, 60, 120, 180, 210, 240, 270, 300, 330, 345, 360, 390, 420,
	480, 525, 540, 570, 600, 630, 660, 720, 765, 780, 840,
};
#define TIME_ZONES ((int) (sizeof time_zones / sizeof time_zones[0]))

/* "UTC", "UTC+10" or "UTC+5:30". */
static void time_zone_name(char *text, size_t size, int minutes)
{
	int a = minutes < 0 ? -minutes : minutes;
	if (minutes == 0)
		snprintf(text, size, "UTC");
	else if (a % 60 == 0)
		snprintf(text, size, "UTC%c%d", minutes < 0 ? '-' : '+', a / 60);
	else
		snprintf(text, size, "UTC%c%d:%02d", minutes < 0 ? '-' : '+', a / 60, a % 60);
}

/* The Wi-Fi network: its name, and its password (8 to 63 characters,
   written in quotes) or a key worked out from it (64 hex digits, written
   as they are: wifi_psk_raw), as wpa_supplicant.conf has them. */
static char wifi_ssid[33], wifi_psk[65], wifi_country[3];
static int wifi_psk_raw;

static void wpa_path(char *path, size_t size)
{
	const char *root = bmlisa_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s", root, len > 0 && root[len - 1] == '/' ? "" : "/", WPA_CONFIG);
}

/* A value from wpa_supplicant.conf: in quotes up to the last one on the
   line, as wpa_supplicant reads it (so a password may have a " in it), or
   up to the end of the line. Returns whether it was in quotes. */
static int copy_quoted(char *dst, size_t size, const char *src)
{
	const char *end = src + strcspn(src, "\r\n");
	int quoted = FALSE;
	if (*src == '"') {
		const char *last;
		src++;
		for (last = end; last > src && last[-1] != '"'; last--)
			;
		if (last > src) {
			end = last - 1;
			quoted = TRUE;
		}
	} else {
		while (end > src && (end[-1] == ' ' || end[-1] == '\t'))
			end--;
	}
	if ((size_t) (end - src) >= size)
		end = src + size - 1;
	memcpy(dst, src, end - src);
	dst[end - src] = '\0';
	return quoted;
}

static void read_wifi_config(void)
{
	char path[256], line[160];
	FILE *f;
	wifi_ssid[0] = wifi_psk[0] = '\0';
	wifi_psk_raw = FALSE;
	strcpy(wifi_country, "US");
	wpa_path(path, sizeof(path));
	f = fopen(path, "r");
	if (f == NULL)
		return;
	while (fgets(line, sizeof(line), f) != NULL) {
		char *p = line + strspn(line, " \t");
		if (strncmp(p, "country=", 8) == 0)
			copy_quoted(wifi_country, sizeof(wifi_country), p + 8);
		else if (strncmp(p, "ssid=", 5) == 0 && wifi_ssid[0] == '\0')
			copy_quoted(wifi_ssid, sizeof(wifi_ssid), p + 5);
		else if (strncmp(p, "psk=", 4) == 0 && wifi_psk[0] == '\0')
			wifi_psk_raw = !copy_quoted(wifi_psk, sizeof(wifi_psk), p + 4);
	}
	fclose(f);
}

static int write_wifi_config(void)
{
	char path[256];
	FILE *f;
	wpa_path(path, sizeof(path));
	f = fopen(path, "w");
	if (f == NULL)
		return FALSE;
	fprintf(f, "country=%s\n\nnetwork={\n\tssid=\"%s\"\n", wifi_country, wifi_ssid);
	if (wifi_psk[0] != '\0' && wifi_psk_raw)
		fprintf(f, "\tpsk=%s\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else if (wifi_psk[0] != '\0')
		fprintf(f, "\tpsk=\"%s\"\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else
		fprintf(f, "\tkey_mgmt=NONE\n");
	fprintf(f, "}\n");
	return fclose(f) == 0;
}

static void edit_wifi(const char *title, char *value, size_t size, int secret)
{
	char text[64];
	snprintf(text, sizeof(text), "%s", value);
	if (osd_edit(title, text, size < sizeof(text) ? size : sizeof(text), secret)) {
		snprintf(value, size, "%s", text);
		if (value == wifi_psk)
			wifi_psk_raw = FALSE;     /* typed: a password */
		if (write_wifi_config())
			reboot_needed = TRUE;
		else
			osd_message("Cannot write " WPA_CONFIG, TRUE);
	}
}

static int compare_signal(const void *a, const void *b)
{
	return ((const struct host_wifi_ap *) b)->signal - ((const struct host_wifi_ap *) a)->signal;
}

/* Returns 1 if a network was chosen, 2 if it also needs a password. */
static int scan_wifi(void)
{
	enum { MAX_APS = 20 };
	static struct host_wifi_ap aps[MAX_APS];
	static char signal[MAX_APS][16];
	struct osd_item items[MAX_APS];
	int n, i, sel = 0, chosen;

	osd_message("Scanning for Wi-Fi networks...", FALSE);
	n = host_wifi_scan(aps, MAX_APS);
	if (n < 0) {
		if (osd_confirm("Wi-Fi is Off", "Switch to Wi-Fi and reboot?")) {
			save_setting("network", "wifi");
			power(0);
		}
		return 0;
	}
	if (n == 0) {
		osd_message("No Wi-Fi networks found.", TRUE);
		return 0;
	}
	qsort(aps, n, sizeof(aps[0]), compare_signal);
	for (i = 0; i < n; i++) {
		snprintf(signal[i], sizeof(signal[i]), "%s%d", aps[i].secure ? "* " : "", aps[i].signal);
		items[i] = (struct osd_item){aps[i].ssid, signal[i], 0, i};
	}
	chosen = osd_menu("Choose a Wi-Fi Network", items, n, &sel);
	if (chosen < 0)
		return 0;
	if (!aps[chosen].secure || strcmp(wifi_ssid, aps[chosen].ssid) != 0) {
		wifi_psk[0] = '\0';
		wifi_psk_raw = FALSE;
	}
	snprintf(wifi_ssid, sizeof(wifi_ssid), "%s", aps[chosen].ssid);
	if (!write_wifi_config()) {
		osd_message("Cannot write " WPA_CONFIG, TRUE);
		return 0;
	}
	save_setting("network", "wifi");
	reboot_needed = TRUE;
	return aps[chosen].secure && wifi_psk[0] == '\0' ? 2 : 1;
}

/* The network clock's line in the Network menu, for Sync Time Now (from
   BMA800XL). */
static char clock_text[40];
static double next_clock_check;

static int clock_changed(void)
{
	char text[sizeof clock_text];
	enum host_clock_state state;
	unsigned retry;
	int minute;
	if (host_time() < next_clock_check)
		return FALSE;
	next_clock_check = host_time() + 0.5;
	state = host_clock_status(&minute, &retry);
	if (minute >= 0)
		snprintf(text, sizeof text, "%02d:%02d%s", minute / 60, minute % 60,
		         state == HOST_CLOCK_SYNCING ? " (syncing...)" : "");
	else if (state == HOST_CLOCK_SYNCING)
		strcpy(text, "Syncing...");
	else if (state == HOST_CLOCK_IDLE && retry > 0)
		snprintf(text, sizeof text, "Not set (retry in %u min)", (retry + 59) / 60);
	else
		strcpy(text, "Not set");
	if (strcmp(text, clock_text) == 0)
		return FALSE;
	strcpy(clock_text, text);
	return TRUE;
}

static void sync_clock(void)
{
	unsigned retry;
	int minute;
	switch (host_clock_status(&minute, &retry)) {
	case HOST_CLOCK_IDLE: host_clock_sync(); break;
	case HOST_CLOCK_OFF: osd_message("Networking is off.", TRUE); break;
	case HOST_CLOCK_WAITING: osd_message("Waiting for the network.", TRUE); break;
	case HOST_CLOCK_SYNCING: break;   /* the menu says so */
	}
}

static void network_menu(void)
{
	enum { N_DEVICE, N_SCAN, N_SSID, N_PASSWORD, N_COUNTRY, N_WEBUI, N_PIN, N_TIMEZONE,
	       N_SYNC, N_REBOOT };
	static const char *const devices[] = {"off", "ethernet", "wifi", NULL};
	static const char *const device_names[] = {"Off", "Ethernet", "Wi-Fi", NULL};
	int sel = 2;
	for (;;) {
		char status[64], tz[16];
		const char *net = host_option("network", "off");
		const char *pin = host_option("webui_pin", "");
		int device = strcmp(net, "ethernet") == 0 ? 1 : strcmp(net, "wifi") == 0 ? 2 : 0;
		int minutes = host_option_int("timezone", 0);
		int chosen, i;

		read_wifi_config();
		host_network_status(status, sizeof(status));
		time_zone_name(tz, sizeof(tz), minutes);
		{
			struct osd_item items[] = {
				{status, NULL, OSD_ITEM_LABEL, -1},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Network", device_names[device], OSD_ITEM_SUBMENU, N_DEVICE},
				{"Scan for Wi-Fi Networks", NULL, OSD_ITEM_SUBMENU, N_SCAN},
				{"Wi-Fi Network", wifi_ssid[0] ? wifi_ssid : "(none)", OSD_ITEM_SUBMENU, N_SSID},
				{"Wi-Fi Password", wifi_psk[0] ? "********" : "(none)", OSD_ITEM_SUBMENU, N_PASSWORD},
				{"Wi-Fi Country", wifi_country, OSD_ITEM_SUBMENU, N_COUNTRY},
				{"Web UI", NULL, check(setting_on("webui", TRUE)), N_WEBUI},
				{"Web UI PIN", pin[0] ? pin : "(none)", OSD_ITEM_SUBMENU, N_PIN},
				{"Time Zone", tz, OSD_ITEM_SUBMENU, N_TIMEZONE},
				{"Sync Time Now", clock_text, 0, N_SYNC},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Changes apply after a reboot.", NULL, OSD_ITEM_LABEL, -1},
				{"Reboot Now", NULL, 0, N_REBOOT},
			};
			next_clock_check = 0.0;
			clock_changed();
			osd_menu_watch(clock_changed);
			chosen = osd_menu("Network", items, sizeof(items) / sizeof(items[0]), &sel);
			osd_menu_watch(NULL);
		}
		switch (chosen) {
		case N_DEVICE:
			i = osd_choose("Network", device_names, device);
			if (i >= 0 && i != device) {
				save_setting("network", devices[i]);
				reboot_needed = TRUE;
			}
			break;
		case N_SCAN:
			if (scan_wifi() == 2) {
				wifi_psk[0] = '\0';
				edit_wifi("Wi-Fi Password", wifi_psk, sizeof(wifi_psk), TRUE);
			}
			break;
		case N_SSID:
			edit_wifi("Wi-Fi Network Name", wifi_ssid, sizeof(wifi_ssid), FALSE);
			break;
		case N_PASSWORD:
			wifi_psk[0] = '\0';
			edit_wifi("Wi-Fi Password (blank: none)", wifi_psk, sizeof(wifi_psk), TRUE);
			break;
		case N_COUNTRY:
			edit_wifi("Two Letter Country Code", wifi_country, sizeof(wifi_country), FALSE);
			break;
		case N_WEBUI:
			save_setting("webui", setting_on("webui", TRUE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case N_PIN: {
			char text[9];
			snprintf(text, sizeof(text), "%s", pin);
			if (osd_edit("Web UI PIN (blank: none)", text, sizeof(text), FALSE)) {
				save_setting("webui_pin", text);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_TIMEZONE: {
			static char labels[TIME_ZONES][12];
			static const char *zones[TIME_ZONES + 1];
			int z, current = -1, utc = 0;
			for (z = 0; z < TIME_ZONES; z++) {
				time_zone_name(labels[z], sizeof(labels[0]), time_zones[z]);
				zones[z] = labels[z];
				if (time_zones[z] == 0)
					utc = z;
				if (time_zones[z] == minutes)
					current = z;
			}
			if (current < 0)
				current = utc;   /* an offset of its own in cmdline.txt */
			zones[TIME_ZONES] = NULL;
			z = osd_choose("Time Zone", zones, current);
			if (z >= 0 && time_zones[z] != minutes) {
				save_setting_int("timezone", time_zones[z]);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_SYNC:
			sync_clock();
			break;
		case N_REBOOT:
			power(0);
			return;
		default:
			return;
		}
	}
}

/* ---- Information ----------------------------------------------------------- */

static void about(void)
{
	char text[720], status[64];
	int w, h;
	host_display_size(&w, &h);
	host_network_status(status, sizeof(status));
	snprintf(text, sizeof(text),
	         "BMLisa " BMLISA_VERSION "\n"
	         "Bare metal Apple Lisa emulator\n"
	         "for the Raspberry Pi.\n\n"
	         "Emulation: IDLE 0.10\n"
	         "by Gilles Fetis (BSD licence).\n"
	         "Based on BMApple2, BMCoco,\n"
	         "BMA800XL and BMC64.\n\n"
	         "Profile: %s\n"
	         "Machine: %s\n"
	         "Hard disk: %s\n"
	         "Display: %dx%d %.2f Hz\n"
	         "Frames: %.2f Hz, %s\n"
	         "Network: %s",
	         bmlisa_profile_running()->name, bmlisa_machine_name(bmlisa_machine()),
	         bmlisa_hard_disk()[0] ? base_name(bmlisa_hard_disk()) : "(none)",
	         w, h, bmlisa_refresh_rate(), LISA_FRAME_RATE,
	         bmlisa_vsync_locked() ? "locked to display" : "timer paced", status);
	osd_info("About BMLisa", text);
}

static void offer_reboot(void)
{
	if (osd_confirm("Reboot?", "Settings changed that need a reboot. Reboot now?"))
		power(0);
}

/* ---- Machine ------------------------------------------------------------------ */

/* The models there are ROMs for; choosing one reboots into it. */
static void machine_menu(void)
{
	char names[BMLISA_MACHINES][48];
	const char *choices[BMLISA_MACHINES + 1];
	int m;
	for (m = 0; m < BMLISA_MACHINES; m++) {
		snprintf(names[m], sizeof names[m], "%s%s", bmlisa_machine_name(m),
		         bmlisa_machine_available(m) ? "" : " (no ROMs)");
		choices[m] = names[m];
	}
	choices[BMLISA_MACHINES] = NULL;
	m = osd_choose("Machine (reboots)", choices, bmlisa_machine() < 0 ? 0 : bmlisa_machine());
	if (m < 0 || m == bmlisa_machine())
		return;
	if (!bmlisa_machine_available(m)) {
		osd_message("Its ROMs aren't in the roms folder (see roms/ROMS.txt).", TRUE);
		return;
	}
	bmlisa_set_machine(m);
}

/* ---- Profiles ------------------------------------------------------------------ */

/* Chooses a profile: with OTHERS, not Main nor the one running (those can't
   be deleted). Returns FALSE for none. */
static int choose_profile(const char *title, int others, struct bmlisa_profile *chosen)
{
	static struct bmlisa_profile list[PROFILES_MAX];
	struct osd_item items[PROFILES_MAX];
	const char *running = bmlisa_profile_running()->id;
	int n_all = bmlisa_profiles_list(list), n = 0, sel = 0, i;
	for (i = 0; i < n_all; i++) {
		int is_running = strcmp(list[i].id, running) == 0;
		if (others && (is_running || strcmp(list[i].id, PROFILE_MAIN) == 0))
			continue;
		if (is_running)
			sel = n;
		items[n++] = (struct osd_item) {list[i].name, is_running ? "running" : NULL, 0, i};
	}
	i = osd_menu(title, items, n, &sel);
	if (i < 0)
		return FALSE;
	*chosen = list[i];
	return TRUE;
}

/* TRUE if the Lisa starts as another profile. */
static int profiles_menu(void)
{
	enum { P_SWITCH, P_NEW, P_DISKS, P_FLOPPY, P_RENAME, P_DELETE };
	int sel = 0;
	for (;;) {
		static struct bmlisa_profile list[PROFILES_MAX];
		const struct bmlisa_profile *running = bmlisa_profile_running();
		int is_main = strcmp(running->id, PROFILE_MAIN) == 0;
		int can_delete = bmlisa_profiles_list(list) > (is_main ? 1 : 2);
		const char *floppy = bmlisa_option("floppy", "");
		struct osd_item items[] = {
			{"Switch to", running->name, OSD_ITEM_SUBMENU, P_SWITCH},
			{"New from the Lisa as It Is", NULL, OSD_ITEM_SUBMENU, P_NEW},
			{"New for Each Hard Disk", NULL, 0, P_DISKS},
			{"Floppy at Start", floppy[0] ? base_name(floppy) : "(none)", OSD_ITEM_SUBMENU, P_FLOPPY},
			{"Rename This Profile", NULL, is_main ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, P_RENAME},
			{"Delete a Profile", NULL, can_delete ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, P_DELETE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Each is a Lisa with its own model,", NULL, OSD_ITEM_LABEL, -1},
			{"hard disk, floppy at start, monitor", NULL, OSD_ITEM_LABEL, -1},
			{"and parameter memory. The rest is the", NULL, OSD_ITEM_LABEL, -1},
			{"same in all.", NULL, OSD_ITEM_LABEL, -1},
		};
		struct bmlisa_profile p;
		char name[PROFILE_NAME_MAX + 1], text[200], why[200];
		int ok = TRUE, reboot;
		switch (osd_menu("Profiles", items, sizeof items / sizeof items[0], &sel)) {
		case P_SWITCH:
			if (!choose_profile("Switch to", FALSE, &p) || strcmp(p.id, running->id) == 0)
				break;
			snprintf(text, sizeof text, "Start the Lisa as %s? Shut the Lisa down first, or "
			         "what isn't saved is lost.", p.name);
			if (!osd_confirm("Switch Profile", text))
				break;
			ok = bmlisa_profile_switch(p.id, &reboot, why, sizeof why);
			if (ok) {
				if (reboot)
					power(0);
				return TRUE;
			}
			break;
		case P_NEW:
			name[0] = '\0';
			if (osd_edit("Name of the New Profile", name, sizeof name, FALSE) && name[0]) {
				ok = bmlisa_profile_create(name, why, sizeof why);
				if (ok) {
					snprintf(text, sizeof text, "The Lisa now runs as %s.", name);
					osd_message(text, TRUE);
				}
			}
			break;
		case P_DISKS:
			ok = bmlisa_profiles_for_hard_disks(why, sizeof why) >= 0;
			if (ok)
				osd_message(why, TRUE);
			break;
		case P_FLOPPY:
			choose_first_floppy();
			break;
		case P_RENAME:
			snprintf(name, sizeof name, "%s", running->name);
			if (osd_edit("Profile Name", name, sizeof name, FALSE) && name[0])
				ok = bmlisa_profile_rename(running->id, name, why, sizeof why);
			break;
		case P_DELETE:
			if (!choose_profile("Delete a Profile", TRUE, &p))
				break;
			snprintf(text, sizeof text, "Delete %s? Its disk images are kept.", p.name);
			if (osd_confirm("Delete Profile", text))
				ok = bmlisa_profile_delete(p.id, why, sizeof why);
			break;
		default:
			return FALSE;
		}
		if (!ok)
			osd_message(why, TRUE);
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Main menu ---------------------------------------------------------------- */

void bmlisa_menu(void)
{
	enum { M_FLOPPY, M_FLOPPY2, M_HARD_DISK, M_POWER_BUTTON, M_RESTART, M_NMI, M_FAST,
	       M_MACHINE, M_PROFILES, M_VIDEO, M_NETWORK, M_ABOUT, M_REBOOT, M_OFF };
	static int sel = 0;
	char title[48];

	snprintf(title, sizeof(title), "BMLisa %s", BMLISA_VERSION);
	reboot_needed = FALSE;
	osd_open();
	for (;;) {
		int two = bmlisa_lisa_floppy_drives() == 2;
		const char *f1 = base_name(bmlisa_floppy(0)), *f2 = base_name(bmlisa_floppy(1));
		struct osd_item items[] = {
			{two ? "Upper Floppy" : "Floppy", f1 ? f1 : "(insert)", OSD_ITEM_SUBMENU, M_FLOPPY},
			{"Lower Floppy", f2 ? f2 : "(insert)", OSD_ITEM_SUBMENU, M_FLOPPY2},
			{"Hard Disk", bmlisa_hard_disk()[0] ? base_name(bmlisa_hard_disk()) : "(none)",
			 OSD_ITEM_SUBMENU, M_HARD_DISK},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Lisa Power Button (F10)", NULL, 0, M_POWER_BUTTON},
			{"Restart the Lisa", NULL, 0, M_RESTART},
			{"Interrupt (NMI)", NULL, 0, M_NMI},
			{"Fast", NULL, check(bmlisa_fast()), M_FAST},
			{"Machine", bmlisa_machine_name(bmlisa_machine()), OSD_ITEM_SUBMENU, M_MACHINE},
			{"Profiles", bmlisa_profile_running()->name, OSD_ITEM_SUBMENU, M_PROFILES},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Video", NULL, OSD_ITEM_SUBMENU, M_VIDEO},
			{"Network", NULL, OSD_ITEM_SUBMENU, M_NETWORK},
			{"About", NULL, OSD_ITEM_SUBMENU, M_ABOUT},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Reboot", NULL, 0, M_REBOOT},
			{"Shut Down", NULL, 0, M_OFF},
		};
		int n_items = sizeof(items) / sizeof(items[0]), k;
		int chosen, leave = FALSE;
		if (!two) {
			/* One drive: no Lower Floppy. */
			for (k = 1; k < n_items - 1; k++)
				items[k] = items[k + 1];
			n_items--;
		}
		chosen = osd_menu(title, items, n_items, &sel);

		switch (chosen) {
		case M_FLOPPY: leave = choose_floppy(0); break;
		case M_FLOPPY2: leave = choose_floppy(1); break;
		case M_HARD_DISK: leave = choose_hard_disk(); break;
		case M_POWER_BUTTON: bmlisa_power_button(); leave = TRUE; break;
		case M_RESTART:
			if (osd_confirm("Restart", "Restart the Lisa? What isn't saved is lost."))
				bmlisa_restart();
			leave = TRUE;
			break;
		case M_NMI: bmlisa_lisa_nmi(); leave = TRUE; break;
		case M_FAST: bmlisa_set_fast(!bmlisa_fast()); break;
		case M_MACHINE: machine_menu(); break;
		case M_PROFILES: leave = profiles_menu(); break;
		case M_VIDEO: video_menu(); break;
		case M_NETWORK: network_menu(); break;
		case M_ABOUT: about(); break;
		case M_REBOOT:
			if (osd_confirm("Reboot", "Reboot BMLisa?"))
				power(0);
			break;
		case M_OFF:
			if (osd_confirm("Shut Down", "Shut down? It's then safe to switch off."))
				power(1);
			break;
		default:
			leave = TRUE;
			break;
		}
		if (leave || osd_closing() || bmlisa_pending_requests())
			break;
	}
	if (reboot_needed && !osd_closing())
		offer_reboot();
	osd_close();
}
