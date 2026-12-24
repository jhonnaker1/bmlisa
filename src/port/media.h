/*
 * media.h - the Lisa's drives and what is in them (media.c).
 *
 * This file is part of BMLisa, a bare metal Apple Lisa emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMLISA_MEDIA_H_
#define BMLISA_MEDIA_H_

#include <stddef.h>

#include "bmlisa.h"

struct bmlisa_drive {
	char id[8];          /* "f0", "f1", "hd" */
	char name[16];       /* "Floppy", "Hard Disk" */
	const char *kind;    /* "floppy" or "hard" */
	const char *image;   /* the path, or NULL */
};

/* The drives, by number: the floppy drive (a Lisa 1's two), then the hard
   disk. */
int bmlisa_media_drives(void);
void bmlisa_media_get(int drive, struct bmlisa_drive *d);

/* Puts the image PATH in DRIVE, in place of the one there, or takes that out,
   as the Lisa runs. A new hard disk starts the Lisa again. FALSE if it can't
   be done, with the reason in WHY. */
int bmlisa_media_insert(int drive, const char *path, char *why, size_t size);
int bmlisa_media_eject(int drive, char *why, size_t size);

/* Whether A and B are the same file, however their paths are written. */
int bmlisa_same_file(const char *a, const char *b);

#endif /* BMLISA_MEDIA_H_ */
