/*
 * test_floppy.cpp - what the Lisa writes to a floppy is in its image before
 * it is ejected (third_party/idle/disk/disk_image.c, as BMLisa changed it).
 *
 * This file is part of BMLisa, a bare metal Apple Lisa emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "idle_port.h"
#undef fopen
#undef exit
#include "disk/disk_image.h"

typedef std::vector<unsigned char> Bytes;

/* What disk_image.c needs of the rest: its files, and no trace. */
extern "C" void bmlisa_idle_exit(int status)
{
	exit(status);
}
extern "C" unsigned bmlisa_m68k_get_reg(void *, int)
{
	return 0;
}
extern "C" FILE *bmlisa_idle_fopen(const char *path, const char *mode)
{
	return fopen(path, mode);
}

static Bytes contents(const char *path)
{
	Bytes b;
	FILE *f = fopen(path, "rb");
	int c;
	while (f != NULL && (c = getc(f)) != EOF)
		b.push_back((unsigned char) c);
	if (f != NULL)
		fclose(f);
	return b;
}

static void check(bool ok, const char *what)
{
	if (ok)
		return;
	printf("floppy: %s\n", what);
	exit(1);
}

int main(int argc, char **argv)
{
	check(argc == 2, "no image given");
	char *path = argv[1];
	Bytes before = contents(path), data(512), tags(12);
	check(before.size() == 84 + 800 * 524, "not a 400K image");
	for (int i = 0; i < 512; i++)
		data[i] = (unsigned char) (i * 7 + 1);
	for (int i = 0; i < 12; i++)
		tags[i] = (unsigned char) (0xa0 + i);

	/* Track 1, sector 3: block 15; the last: track 79, sector 7. */
	check(dc42_insert(path, 0) == 0, "can't insert it");
	check(write_sector(0, 1, 3, 0, data.data(), tags.data()) == 0, "can't write");
	check(write_sector(0, 79, 7, 0, data.data(), tags.data()) == 0, "can't write the last block");
	fflush(NULL);   /* every second (sync_files() in platform.c) */
	Bytes expected = before;
	const int blocks[] = {15, 799};
	for (int b : blocks) {
		memcpy(&expected[84 + b * 512], data.data(), 512);
		memcpy(&expected[84 + 800 * 512 + b * 12], tags.data(), 12);
	}
	check(contents(path) == expected, "the image isn't what was written, before the eject");

	/* The eject only adds the checksums, at 72 to 79. */
	unclamp(0);
	Bytes after = contents(path);
	check(after.size() == expected.size() && memcmp(&after[84], &expected[84], after.size() - 84) == 0,
	      "the eject changed the disk");
	check(memcmp(&after[72], &before[72], 8) != 0, "the eject didn't write the checksums");

	/* Read back, and formatted. */
	unsigned char *d, *t;
	int n, m;
	check(dc42_insert(path, 0) == 0 && read_sector(0, 1, 3, 0, &d, &t, &n, &m) == 0
	      && n == 512 && m == 12 && memcmp(d, data.data(), 512) == 0
	      && memcmp(t, tags.data(), 12) == 0, "it isn't read back");
	check(format_floppy(0) == 0, "can't format");
	fflush(NULL);
	Bytes blank = contents(path);
	check(blank.size() == before.size(), "formatting changed the size");
	for (size_t i = 84; i < blank.size(); i++)
		check(blank[i] == 0, "formatting isn't in the image before the eject");
	unclamp(0);
	unclamp(0);     /* an empty drive */
	printf("floppy: written through\n");
	return 0;
}
