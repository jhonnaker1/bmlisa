/*
 * screen_capture.c - PNG captures of the Lisa's screen.
 *
 * Shift+F12 (platform.c) or the web UI's button saves the Lisa's screen, in
 * the monitor's colour, before the display's scaling, filters and messages,
 * as the next number in the card's screencaptures folder. Files there are
 * never overwritten.
 *
 * The files' names and the web UI's requests are BMA800XL's (through
 * BMAtariST, BMMacintosh, BMNeXT, BMAmiga and BMTRS80). The PNGs are written
 * here, with zlib: the Lisa's screen is one bit a pixel, and so are they. A
 * pHYs chunk gives the pixels' shape (the 720 x 364 screen is 4:3), for the
 * programs that look at it.
 *
 * This file is part of BMLisa, a bare metal Apple Lisa emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include "bmlisa.h"
#include "lisa.h"
#include "osd.h"
#include "screen_capture.h"

#define CAPTURE_FOLDER "screencaptures"

/* The screen as PNG has it: each line after its filter byte, 1 a black
   pixel, as in the Lisa's memory. */
#define LINE (1 + LISA_SCREEN_BYTES_PER_LINE)
static uint8_t raw[LINE * LISA_SCREEN_H];

/* ---- PNG ---------------------------------------------------------------------- */

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v >> 24;
	p[1] = v >> 16;
	p[2] = v >> 8;
	p[3] = v;
}

static int write_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t size)
{
	uint8_t head[8], tail[4];
	uLong crc;
	put32(head, size);
	memcpy(head + 4, type, 4);
	crc = crc32(0, head + 4, 4);
	if (size > 0)
		crc = crc32(crc, data, size);
	put32(tail, crc);
	return fwrite(head, 1, 8, f) == 8
	       && (size == 0 || fwrite(data, 1, size, f) == size)
	       && fwrite(tail, 1, 4, f) == 4;
}

/* The picture, compressed, as IDAT chunks. */
static int write_data(FILE *f)
{
	static uint8_t piece[8 * 1024];
	z_stream z;
	int r, ok = TRUE;
	memset(&z, 0, sizeof z);
	if (deflateInit(&z, Z_DEFAULT_COMPRESSION) != Z_OK)
		return FALSE;
	z.next_in = raw;
	z.avail_in = sizeof raw;
	do {
		z.next_out = piece;
		z.avail_out = sizeof piece;
		r = deflate(&z, Z_FINISH);
		if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR)
			ok = FALSE;
		if (ok && z.avail_out < sizeof piece)
			ok = write_chunk(f, "IDAT", piece, (uint32_t) (sizeof piece - z.avail_out));
	} while (ok && r != Z_STREAM_END);
	deflateEnd(&z);
	return ok;
}

static int write_png(FILE *f)
{
	static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
	uint8_t header[13], palette[2 * 3], shape[9];
	unsigned colour = bmlisa_monitor_colour();

	put32(header, LISA_SCREEN_W);
	put32(header + 4, LISA_SCREEN_H);
	header[8] = 1;                      /* bits */
	header[9] = 3;                      /* a palette */
	header[10] = header[11] = header[12] = 0;
	palette[0] = colour >> 16;
	palette[1] = colour >> 8;
	palette[2] = colour;
	memset(palette + 3, 0, 3);          /* a bit that is set is black */
	/* Pixels to a unit across and down: 720 across take 4/3 of what 364
	   down do. */
	put32(shape, LISA_SCREEN_W * 3);
	put32(shape + 4, LISA_SCREEN_H * 4);
	shape[8] = 0;                       /* no unit: only the shape */
	return fwrite(signature, 1, 8, f) == 8
	       && write_chunk(f, "IHDR", header, sizeof header)
	       && write_chunk(f, "PLTE", palette, sizeof palette)
	       && write_chunk(f, "pHYs", shape, sizeof shape)
	       && write_data(f)
	       && write_chunk(f, "IEND", NULL, 0);
}

/* ---- File names ------------------------------------------------------------- */

/* The number NAME starts with, or 0 if it isn't a capture's. */
static unsigned capture_number(const char *name)
{
	unsigned n = 0;
	int i;
	for (i = 0; i < BMLISA_CAPTURE_NUMBER_WIDTH; i++) {
		if (name[i] < '0' || name[i] > '9')
			return 0;
		n = n * 10 + (name[i] - '0');
	}
	return name[i] == '-' ? n : 0;
}

/* One more than the highest number in the folder, or 0 if it can't be read. */
static unsigned next_number(const char *folder)
{
	unsigned highest = 0;
	struct dirent *e;
	DIR *dir = opendir(folder);
	if (dir == NULL) {
		printf("Screen capture: cannot open %s: %s\n", folder, strerror(errno));
		return 0;
	}
	while ((e = readdir(dir)) != NULL) {
		unsigned n = capture_number(e->d_name);
		if (n > highest)
			highest = n;
	}
	closedir(dir);
	return highest + 1;
}

/* "lisa2", from "Lisa 2". */
static void machine_label(char label[BMLISA_CAPTURE_LABEL_MAX])
{
	const char *p = bmlisa_machine_name(bmlisa_machine());
	int n = 0;
	for (; *p != '\0' && n < BMLISA_CAPTURE_LABEL_MAX - 1; p++) {
		if (*p >= 'A' && *p <= 'Z')
			label[n++] = *p - 'A' + 'a';
		else if ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))
			label[n++] = *p;
	}
	label[n] = '\0';
}

/* ---- Captures ----------------------------------------------------------------- */

/* Saves the picture taken; NAME is the file's. */
static int save_capture(char name[BMLISA_CAPTURE_FILENAME_MAX])
{
	char folder[256], path[256 + 1 + BMLISA_CAPTURE_FILENAME_MAX];
	char label[BMLISA_CAPTURE_LABEL_MAX];
	unsigned number;
	int written, closed;
	FILE *f;

	bmlisa_card_path(folder, sizeof folder, "", CAPTURE_FOLDER);
	if (mkdir(folder, 0777) != 0 && errno != EEXIST) {
		printf("Screen capture: cannot create %s: %s\n", folder, strerror(errno));
		return FALSE;
	}
	/* The folder is read each time: the web UI can change it. */
	number = next_number(folder);
	if (number == 0)
		return FALSE;
	if (number > BMLISA_CAPTURE_NUMBER_MAX) {
		printf("Screen capture: no numbers left in %s\n", folder);
		return FALSE;
	}
	machine_label(label);
	snprintf(name, BMLISA_CAPTURE_FILENAME_MAX, "%0*u-%s.png",
	         BMLISA_CAPTURE_NUMBER_WIDTH, number, label);
	snprintf(path, sizeof path, "%s/%s", folder, name);
	f = fopen(path, "wb");
	if (f == NULL) {
		printf("Screen capture: cannot create %s: %s\n", path, strerror(errno));
		return FALSE;
	}
	written = write_png(f);
	closed = fclose(f) == 0;
	if (!written || !closed) {
		printf("Screen capture: cannot write %s\n", path);
		unlink(path);
		return FALSE;
	}
	printf("Screen capture saved: %s\n", path);
	return TRUE;
}

static int key_pending;

void bmlisa_capture_key(void)
{
	key_pending = TRUE;
}

/* The web UI's request, from BMA800XL. */
enum {
	STATE_IDLE, STATE_QUEUED, STATE_SAVING, STATE_SAVED, STATE_FAILED, STATE_ABANDONED
};
static int web_state;
static char web_name[BMLISA_CAPTURE_FILENAME_MAX];

static int change_state(int from, int to)
{
	return __atomic_compare_exchange_n(&web_state, &from, to, 0,
	                                   __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

int bmlisa_request_screen_capture(void)
{
	return change_state(STATE_IDLE, STATE_QUEUED);
}

enum bmlisa_capture_result
bmlisa_screen_capture_result(char name[BMLISA_CAPTURE_FILENAME_MAX], int timeout)
{
	for (;;) {
		int state = __atomic_load_n(&web_state, __ATOMIC_ACQUIRE);
		if (state == STATE_SAVED || state == STATE_FAILED) {
			if (state == STATE_SAVED)
				strcpy(name, web_name);
			__atomic_store_n(&web_state, STATE_IDLE, __ATOMIC_RELEASE);
			return state == STATE_SAVED ? BMLISA_CAPTURE_SAVED
			                            : BMLISA_CAPTURE_FAILED;
		}
		if (!timeout)
			return BMLISA_CAPTURE_PENDING;
		if (state == STATE_IDLE || state == STATE_ABANDONED
		    || (state == STATE_QUEUED && change_state(state, STATE_IDLE))
		    || (state == STATE_SAVING && change_state(state, STATE_ABANDONED)))
			return BMLISA_CAPTURE_TIMED_OUT;
	}
}

static int web_waiting(void)
{
	return __atomic_load_n(&web_state, __ATOMIC_ACQUIRE) == STATE_QUEUED;
}

/* The Lisa's screen into raw: black while the Lisa is off. */
static void take_picture(void)
{
	const uint8_t *screen = bmlisa_capture_screen();
	int y;
	for (y = 0; y < LISA_SCREEN_H; y++) {
		uint8_t *out = raw + (size_t) y * LINE;
		out[0] = 0;                 /* the PNG filter: none */
		if (screen != NULL)
			memcpy(out + 1, screen + (size_t) y * LISA_SCREEN_BYTES_PER_LINE,
			       LISA_SCREEN_BYTES_PER_LINE);
		else
			memset(out + 1, 0xff, LISA_SCREEN_BYTES_PER_LINE);
	}
}

/* Tells whoever asked. */
static void finish(int web, int saved, const char *name)
{
	char text[BMLISA_CAPTURE_FILENAME_MAX + 8];
	key_pending = FALSE;
	if (saved)
		snprintf(text, sizeof text, "Saved: %s", name);
	osd_notify(saved ? text : "Screen capture failed");
	if (web) {
		if (saved)
			strcpy(web_name, name);
		/* Given up on meanwhile: nobody collects it. */
		if (!change_state(STATE_SAVING, saved ? STATE_SAVED : STATE_FAILED))
			__atomic_store_n(&web_state, STATE_IDLE, __ATOMIC_RELEASE);
	}
}

int bmlisa_do_captures(void)
{
	char name[BMLISA_CAPTURE_FILENAME_MAX] = "";
	int web;
	if (!key_pending && !web_waiting())
		return FALSE;
	web = change_state(STATE_QUEUED, STATE_SAVING);
	take_picture();
	finish(web, save_capture(name), name);
	return TRUE;
}

void bmlisa_refuse_captures(void)
{
	if (!change_state(STATE_QUEUED, STATE_SAVING))
		return;
	printf("Screen capture: a menu is open\n");
	if (!change_state(STATE_SAVING, STATE_FAILED))
		__atomic_store_n(&web_state, STATE_IDLE, __ATOMIC_RELEASE);
}
