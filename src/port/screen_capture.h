/*
 * screen_capture.h - PNG captures of the Lisa's screen (screen_capture.c).
 *
 * The request functions for the web UI are from BMA800XL's
 * screen_capture_request.h, through BMNeXT and BMAmiga.
 *
 * This file is part of BMLisa, a bare metal Apple Lisa emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMLISA_SCREEN_CAPTURE_H_
#define BMLISA_SCREEN_CAPTURE_H_

#include <stddef.h>

/* "000001-lisa2.png", with the model's name. */
#define BMLISA_CAPTURE_NUMBER_WIDTH 6
#define BMLISA_CAPTURE_NUMBER_MAX 999999U
#define BMLISA_CAPTURE_LABEL_MAX 40
#define BMLISA_CAPTURE_FILENAME_MAX \
	(BMLISA_CAPTURE_NUMBER_WIDTH + 1 + BMLISA_CAPTURE_LABEL_MAX + 4)

#ifdef __cplusplus
extern "C" {
#endif

/* The key (Shift+F12): a capture of the next picture. */
void bmlisa_capture_key(void);

/* Called while the Lisa runs (platform.c): saves its picture, if a capture
   was asked for (TRUE: it took a while). */
int bmlisa_do_captures(void);
/* While a menu waits: the web UI is told that there is no picture. */
void bmlisa_refuse_captures(void);

/* For the web UI. Only the caller whose request was accepted (not 0) may
   collect its result; with TIMEOUT it gives up. */
enum bmlisa_capture_result {
	BMLISA_CAPTURE_PENDING, BMLISA_CAPTURE_SAVED,
	BMLISA_CAPTURE_FAILED, BMLISA_CAPTURE_TIMED_OUT
};
int bmlisa_request_screen_capture(void);
enum bmlisa_capture_result
bmlisa_screen_capture_result(char name[BMLISA_CAPTURE_FILENAME_MAX], int timeout);

#ifdef __cplusplus
}
#endif

#endif /* BMLISA_SCREEN_CAPTURE_H_ */
