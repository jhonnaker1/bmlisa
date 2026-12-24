/*
 * media.c - putting disks in the Lisa's drives and taking them out, for the
 * web UI (webjob.c).
 *
 * The drives themselves are platform.c's. What the menu leaves to whoever is
 * choosing is checked here: that the image is one for that drive (a .dc42
 * can be a floppy or LisaEm's hard disk), and that it isn't in another
 * already (two drives writing to one image ruin it).
 *
 * The idea and the web UI's side are BMNeXT's, through BMAmiga and BMTRS80.
 *
 * This file is part of BMLisa, a bare metal Apple Lisa emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "lisa.h"
#include "media.h"

int bmlisa_media_drives(void)
{
	return bmlisa_lisa_floppy_drives() + 1;
}

void bmlisa_media_get(int drive, struct bmlisa_drive *d)
{
	int floppies = bmlisa_lisa_floppy_drives();
	memset(d, 0, sizeof *d);
	if (drive < floppies) {
		snprintf(d->id, sizeof d->id, "f%d", drive & 1);
		snprintf(d->name, sizeof d->name, "%s",
		         floppies == 1 ? "Floppy" : drive == 0 ? "Upper Floppy" : "Lower Floppy");
		d->kind = "floppy";
		d->image = bmlisa_floppy(drive);
	} else {
		snprintf(d->id, sizeof d->id, "hd");
		snprintf(d->name, sizeof d->name, "Hard Disk");
		d->kind = "hard";
		d->image = bmlisa_hard_disk()[0] != '\0' ? bmlisa_hard_disk() : NULL;
	}
}

/* PATH as one from the card's root or a stick's: without "SD:", and without
   the slashes and "./" at its start. */
static const char *plain_path(const char *path, char *buf, size_t size)
{
	if (bmlisa_usb_path(path, buf, size) >= 0)
		path = buf;
	if (strncasecmp(path, "SD:", 3) == 0)
		path += 3;
	while (path[0] == '/' || (path[0] == '.' && path[1] == '/'))
		path++;
	return path;
}

/* FAT's names don't differ in case, and a path can have a "./" or a "//"
   in it. */
int bmlisa_same_file(const char *a, const char *b)
{
	char buf_a[640], buf_b[640];
	a = plain_path(a, buf_a, sizeof buf_a);
	b = plain_path(b, buf_b, sizeof buf_b);
	for (;;) {
		while (a[0] == '/' && (a[1] == '/' || (a[1] == '.' && a[2] == '/')))
			a += a[1] == '/' ? 1 : 2;
		while (b[0] == '/' && (b[1] == '/' || (b[1] == '.' && b[2] == '/')))
			b += b[1] == '/' ? 1 : 2;
		if (strncasecmp(a, b, 1) != 0)
			return FALSE;
		if (*a == '\0')
			return TRUE;
		a++;
		b++;
	}
}

/* Whether PATH can go in DRIVE; if not, WHY says so. */
static int usable(int drive, const char *path, char *why, size_t size)
{
	struct stat st;
	struct bmlisa_drive d;
	int other;
	if (stat(path, &st) != 0 || S_ISDIR(st.st_mode)) {
		snprintf(why, size, "The file can't be read.");
		return FALSE;
	}
	if (st.st_size == 0) {
		snprintf(why, size, "The file is empty.");
		return FALSE;
	}
	for (other = 0; other < bmlisa_media_drives(); other++) {
		bmlisa_media_get(other, &d);
		if (d.image != NULL && bmlisa_same_file(d.image, path)) {
			snprintf(why, size, "It is already in: %s.", d.name);
			return FALSE;
		}
	}
	bmlisa_media_get(drive, &d);
	if (strcmp(d.kind, "hard") == 0) {
		if (bmlisa_lisa_hard_disk_blocks(path, NULL) != 0)
			return TRUE;
		snprintf(why, size, "It isn't a ProFile hard disk image (raw, or LisaEm's .dc42).");
	} else {
		if (bmlisa_lisa_is_floppy_image(path))
			return TRUE;
		snprintf(why, size, bmlisa_lisa_hard_disk_blocks(path, NULL) != 0
		         ? "It is a hard disk image."
		         : "It isn't a floppy image the Lisa can read (Disk Copy 4.2).");
	}
	return FALSE;
}

int bmlisa_media_insert(int drive, const char *path, char *why, size_t size)
{
	struct bmlisa_drive d;
	if (!usable(drive, path, why, size))
		return FALSE;
	bmlisa_media_get(drive, &d);
	if (strcmp(d.kind, "hard") == 0 ? !bmlisa_set_hard_disk(path)
	                                : !bmlisa_insert_floppy(path, drive)) {
		snprintf(why, size, "The image can't be used.");
		return FALSE;
	}
	return TRUE;
}

int bmlisa_media_eject(int drive, char *why, size_t size)
{
	struct bmlisa_drive d;
	bmlisa_media_get(drive, &d);
	if (d.image == NULL) {
		snprintf(why, size, "There is nothing in it.");
		return FALSE;
	}
	if (strcmp(d.kind, "hard") == 0)
		bmlisa_eject_hard_disk();
	else
		bmlisa_eject_floppy(drive);
	return TRUE;
}
