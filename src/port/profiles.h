/*
 * profiles.h - profiles: more than one Lisa on the card (profiles.c).
 *
 * This file is part of BMLisa, a bare metal Apple Lisa emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMLISA_PROFILES_H_
#define BMLISA_PROFILES_H_

#include <stddef.h>

#define PROFILE_MAIN "main"
#define PROFILE_ID_MAX 32
#define PROFILE_NAME_MAX 32
#define PROFILES_MAX 64

struct bmlisa_profile {
	char id[PROFILE_ID_MAX + 1];      /* its folder in profiles/, or "main" */
	char name[PROFILE_NAME_MAX + 1];
};

/* What a profile sets up. */
#define PROFILE_DISKS_MAX 2        /* the hard disk and a floppy */
#define PROFILE_TAGS_MAX 1
struct bmlisa_profile_summary {
	char machine[24];                 /* "Lisa 2" */
	int tags;
	char tag[PROFILE_TAGS_MAX][24];   /* "Green screen" */
	int disks;
	struct {
		char drive[12];               /* "Hard disk" */
		char image[128];              /* its name, without the folder */
	} disk[PROFILE_DISKS_MAX];
};

/* The settings, in place of host_option() and the others (host.h): the
   Lisa's own (machine, harddisk, floppy, monitor) are the running profile's,
   all the others the card's bmlisa.cfg's. */
const char *bmlisa_option(const char *name, const char *default_value);
/* Changes a setting and saves it. FALSE if it can't be. */
int bmlisa_option_save(const char *name, const char *value);
/* The running profile's bmlisa.pram, the Lisa's parameter memory. */
void bmlisa_pram_path(char *path, size_t size);

/* At boot, before any of the settings are used: the profile to start with. */
void bmlisa_profiles_start(void);
/* Something to tell about it ("" if not): the one chosen couldn't be used. */
const char *bmlisa_profiles_message(void);

const struct bmlisa_profile *bmlisa_profile_running(void);
/* Main, then the others by name. Returns how many. */
int bmlisa_profiles_list(struct bmlisa_profile list[PROFILES_MAX]);
void bmlisa_profile_summary(const char *id, struct bmlisa_profile_summary *s);

/* Each FALSE if it can't be done, with the reason in WHY. */

/* Changes to profile ID: the Lisa starts again with its disks and settings at
   once, unless it is another model. *REBOOT is then TRUE, and the reboot the
   caller's to ask for (bmlisa_request_power()). */
int bmlisa_profile_switch(const char *id, int *reboot, char *why, size_t size);
/* A new profile with the settings, disks and parameter memory as they are,
   which the Lisa goes on running as. */
int bmlisa_profile_create(const char *name, char *why, size_t size);
int bmlisa_profile_rename(const char *id, const char *name, char *why, size_t size);
int bmlisa_profile_delete(const char *id, char *why, size_t size);
/* A profile for each hard disk image in the card's disks folder that no
   profile has, named after it, with blank parameter memory and no floppy.
   Returns how many were made, or -1. The one running stays. */
int bmlisa_profiles_for_hard_disks(char *why, size_t size);

#endif /* BMLISA_PROFILES_H_ */
