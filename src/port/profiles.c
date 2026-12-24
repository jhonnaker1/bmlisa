/*
 * profiles.c - profiles: more than one Lisa on the card.
 *
 * A profile is a Lisa with its own settings, one each for the Lisa Office
 * System, the Workshop, Xenix and MacWorks, say: the model, the hard disk,
 * the floppy to start with, the monitor's colour and the parameter memory,
 * the Lisa's own battery-backed settings, which those systems use each in
 * its own way. Main is the one in the card's root, there without any
 * profiles; each of the others has a folder in profiles/:
 *
 *   profiles/<folder>/bmlisa.cfg     its settings
 *   profiles/<folder>/bmlisa.pram    its parameter memory
 *   profiles/<folder>/profile.txt    its name (name=...)
 *   profiles/active.txt              the one to start (profile=<folder>)
 *
 * The other settings (video, network) stay in the root's bmlisa.cfg, the same
 * for all of them, and the disk images aren't copied: a profile names them
 * where they are. IDLE starts its Lisa once, so changing to a profile with
 * another model reboots the Pi; otherwise the Lisa just starts again.
 *
 * The files and what can be done with them are as in BMA800XL's profiles
 * (its src/profiles/, from BMC64's by aminch), BMNeXT's, BMAmiga's and
 * BMTRS80's.
 *
 * This file is part of BMLisa, a bare metal Apple Lisa emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../host.h"
#include "bmlisa.h"
#include "lisa.h"
#include "media.h"
#include "profiles.h"

#define FOLDER "profiles"
#define ACTIVE_FILE "active.txt"
#define NAME_FILE "profile.txt"
#define SETTINGS_FILE "bmlisa.cfg"
#define PRAM_FILE "bmlisa.pram"

static struct bmlisa_profile running = {PROFILE_MAIN, "Main"};
static char message[120];

const struct bmlisa_profile *bmlisa_profile_running(void)
{
	return &running;
}

const char *bmlisa_profiles_message(void)
{
	return message;
}

static int is_main(const char *id)
{
	return strcmp(id, PROFILE_MAIN) == 0;
}

/* A profile's folder: lower case letters, digits and "-". */
static int valid_id(const char *id)
{
	size_t n = strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-");
	return n > 0 && n <= PROFILE_ID_MAX && id[n] == '\0';
}

/* FILE of profile ID; Main's are in the card's root. */
static void profile_path(const char *id, const char *file, char *path, size_t size)
{
	char name[sizeof FOLDER + 1 + PROFILE_ID_MAX + 1 + 32];
	if (is_main(id))
		snprintf(name, sizeof name, "%s", file);
	else
		snprintf(name, sizeof name, "%s/%s%s%s", FOLDER, id, file[0] ? "/" : "", file);
	bmlisa_card_path(path, size, "", name);
}

static int file_exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* ---- The settings ---------------------------------------------------------------- */

/* The settings a profile has of its own. */
enum { K_MACHINE, K_HARD_DISK, K_FLOPPY, K_MONITOR };
static const char *const keys[] = {"machine", "harddisk", "floppy", "monitor"};
#define N_KEYS ((int) (sizeof keys / sizeof keys[0]))

/* The running profile's, unless it is Main. */
static char values[N_KEYS][256];   /* as src/options.h */
static int has_value[N_KEYS];

static int find_key(const char *name)
{
	int k;
	for (k = 0; k < N_KEYS; k++)
		if (strcmp(name, keys[k]) == 0)
			return k;
	return -1;
}

const char *bmlisa_option(const char *name, const char *default_value)
{
	int k = is_main(running.id) ? -1 : find_key(name);
	if (k < 0)
		return host_option(name, default_value);
	return has_value[k] ? values[k] : default_value;
}

/* ---- Small files of name=value lines ----------------------------------------- */

/* LINE as a name and its value, trimmed; FALSE if it isn't name=value. */
static int parse_pair(char *line, char **name, char **value)
{
	char *p = line + strspn(line, " \t"), *eq = strchr(p, '='), *end;
	if (*p == '#' || eq == NULL)
		return FALSE;
	for (end = eq; end > p && strchr(" \t", end[-1]) != NULL; end--)
		;
	*end = '\0';
	*name = p;
	p = eq + 1 + strspn(eq + 1, " \t");
	for (end = p + strlen(p); end > p && strchr(" \t\r\n", end[-1]) != NULL; end--)
		;
	*end = '\0';
	*value = p;
	return TRUE;
}

/* The next name=value line of F; FALSE at its end. */
static int read_pair(FILE *f, char *line, size_t size, char **name, char **value)
{
	while (fgets(line, (int) size, f) != NULL)
		if (parse_pair(line, name, value))
			return TRUE;
	return FALSE;
}

/* A file is replaced by taking it away and giving the new one its name
   (FatFs doesn't rename over a file): if the power went in between, the new
   one is there under its temporary name. */
static FILE *open_pairs(const char *path)
{
	char temp[600];
	if (!file_exists(path)) {
		snprintf(temp, sizeof temp, "%s.new", path);
		if (file_exists(temp))
			rename(temp, path);
	}
	return fopen(path, "r");
}

static int read_value(const char *path, const char *key, char *value, size_t size)
{
	char line[320], *name, *v;
	int found = FALSE;
	FILE *f = open_pairs(path);
	if (f == NULL)
		return FALSE;
	while (read_pair(f, line, sizeof line, &name, &v))
		if (strcmp(name, key) == 0) {
			snprintf(value, size, "%s", v);
			found = TRUE;
		}
	fclose(f);
	return found;
}

/* A new file with N pairs (those without a value left out), put in place of
   the old one once it is whole. */
static int write_pairs(const char *path, const char *const names[], const char *const v[], int n)
{
	char temp[600];
	FILE *f;
	int ok = TRUE, i;
	snprintf(temp, sizeof temp, "%s.new", path);
	f = fopen(temp, "w");
	if (f == NULL)
		return FALSE;
	for (i = 0; i < n; i++)
		if (v[i] != NULL)
			ok = fprintf(f, "%s=%s\n", names[i], v[i]) > 0 && ok;
	ok = fclose(f) == 0 && ok;
	if (!ok) {
		unlink(temp);
		return FALSE;
	}
	unlink(path);
	return rename(temp, path) == 0;
}

static int write_value(const char *path, const char *key, const char *value)
{
	return write_pairs(path, &key, &value, 1);
}

static int write_active(const char *id)
{
	char path[512];
	bmlisa_card_path(path, sizeof path, "", FOLDER);
	mkdir(path, 0777);
	bmlisa_card_path(path, sizeof path, FOLDER, ACTIVE_FILE);
	return write_value(path, "profile", id);
}

static int write_settings(const char *id, const char *const v[N_KEYS])
{
	char path[512];
	profile_path(id, SETTINGS_FILE, path, sizeof path);
	return write_pairs(path, keys, v, N_KEYS);
}

/* Profile ID's settings, NULL for those it hasn't; Main's too. FALSE if they
   can't be read. */
static int read_settings(const char *id, char v[N_KEYS][256], int has[N_KEYS])
{
	char path[512], line[320], *name, *value;
	FILE *f;
	int k;
	memset(has, 0, N_KEYS * sizeof has[0]);
	if (is_main(id)) {
		for (k = 0; k < N_KEYS; k++) {
			const char *now = host_option(keys[k], NULL);
			has[k] = now != NULL;
			snprintf(v[k], sizeof v[k], "%s", now != NULL ? now : "");
		}
		return TRUE;
	}
	profile_path(id, SETTINGS_FILE, path, sizeof path);
	f = open_pairs(path);
	if (f == NULL)
		return FALSE;
	while (read_pair(f, line, sizeof line, &name, &value)) {
		k = find_key(name);
		if (k < 0)
			continue;
		snprintf(v[k], sizeof v[k], "%s", value);
		has[k] = TRUE;
	}
	fclose(f);
	return TRUE;
}

int bmlisa_option_save(const char *name, const char *value)
{
	int k = is_main(running.id) ? -1 : find_key(name);
	if (k < 0)
		return host_option_set(name, value) && host_options_save();
	if (strlen(value) >= sizeof values[k])
		return FALSE;
	/* VALUE may be the setting itself. */
	memmove(values[k], value, strlen(value) + 1);
	has_value[k] = TRUE;
	{
		const char *v[N_KEYS];
		for (k = 0; k < N_KEYS; k++)
			v[k] = has_value[k] ? values[k] : NULL;
		return write_settings(running.id, v);
	}
}

void bmlisa_pram_path(char *path, size_t size)
{
	profile_path(running.id, PRAM_FILE, path, size);
}

/* ---- The list ------------------------------------------------------------------ */

/* Printable ASCII, without spaces at the ends. */
static int valid_name(const char *name, char *why, size_t size)
{
	size_t n = strlen(name), i;
	for (i = 0; i < n; i++)
		if ((unsigned char) name[i] < ' ' || (unsigned char) name[i] > '~')
			break;
	if (n == 0 || n > PROFILE_NAME_MAX || i < n || name[0] == ' ' || name[n - 1] == ' ') {
		snprintf(why, size, "A profile's name is 1 to %d plain letters, digits and signs.",
		         PROFILE_NAME_MAX);
		return FALSE;
	}
	return TRUE;
}

static int read_profile(const char *id, struct bmlisa_profile *p)
{
	char path[512], ignored[8];
	if (!valid_id(id))
		return FALSE;
	snprintf(p->id, sizeof p->id, "%s", id);
	if (is_main(id)) {
		strcpy(p->name, "Main");
		return TRUE;
	}
	profile_path(id, NAME_FILE, path, sizeof path);
	return read_value(path, "name", p->name, sizeof p->name)
	       && valid_name(p->name, ignored, sizeof ignored);
}

static int by_name(const void *a, const void *b)
{
	const struct bmlisa_profile *x = a, *y = b;
	int order = strcasecmp(x->name, y->name);
	return order != 0 ? order : strcmp(x->id, y->id);
}

int bmlisa_profiles_list(struct bmlisa_profile list[PROFILES_MAX])
{
	char path[512];
	struct dirent *e;
	DIR *dir;
	int n = 1;
	read_profile(PROFILE_MAIN, &list[0]);
	bmlisa_card_path(path, sizeof path, "", FOLDER);
	dir = opendir(path);
	if (dir == NULL)
		return n;
	while (n < PROFILES_MAX && (e = readdir(dir)) != NULL)
		if (!is_main(e->d_name) && read_profile(e->d_name, &list[n]))
			n++;
	closedir(dir);
	qsort(list + 1, n - 1, sizeof list[0], by_name);
	return n;
}

static void add_disk(struct bmlisa_profile_summary *s, const char *drive, const char *image)
{
	const char *slash = strrchr(image, '/');
	if (image[0] == '\0' || s->disks >= PROFILE_DISKS_MAX)
		return;
	snprintf(s->disk[s->disks].drive, sizeof s->disk[0].drive, "%s", drive);
	snprintf(s->disk[s->disks].image, sizeof s->disk[0].image, "%.127s",
	         slash ? slash + 1 : image);
	s->disks++;
}

void bmlisa_profile_summary(const char *id, struct bmlisa_profile_summary *s)
{
	char v[N_KEYS][256], path[512];
	int has[N_KEYS];
	memset(s, 0, sizeof *s);
	if (!read_settings(id, v, has))
		return;
	snprintf(s->machine, sizeof s->machine, "%s",
	         bmlisa_machine_name(bmlisa_choose_machine(has[K_MACHINE] ? v[K_MACHINE] : "")));
	if (has[K_MONITOR] && v[K_MONITOR][0] != '\0' && strcmp(v[K_MONITOR], "white") != 0)
		snprintf(s->tag[s->tags++], sizeof s->tag[0], "%.12s screen", v[K_MONITOR]);
	bmlisa_hard_disk_path(has[K_HARD_DISK] ? v[K_HARD_DISK] : "", path, sizeof path);
	add_disk(s, "Hard disk", path);
	if (has[K_FLOPPY])
		add_disk(s, "Floppy", v[K_FLOPPY]);
}

/* ---- Starting and changing ------------------------------------------------------ */

void bmlisa_profiles_start(void)
{
	char path[512], id[PROFILE_ID_MAX + 2];
	struct bmlisa_profile p;
	bmlisa_card_path(path, sizeof path, FOLDER, ACTIVE_FILE);
	if (read_value(path, "profile", id, sizeof id) && !is_main(id)) {
		if (read_profile(id, &p) && read_settings(id, values, has_value)) {
			running = p;
		} else {
			snprintf(message, sizeof message, "Profile %s can't be read: started Main", id);
			printf("BMLisa: %s\n", message);
		}
	}
	printf("BMLisa: profile %s\n", running.name);
}

static int cannot_write(char *why, size_t size)
{
	snprintf(why, size, "The SD card can't be written to.");
	return FALSE;
}

static int no_such_profile(char *why, size_t size)
{
	snprintf(why, size, "There is no such profile.");
	return FALSE;
}

int bmlisa_profile_switch(const char *id, int *reboot, char *why, size_t size)
{
	char v[N_KEYS][256], disk[512];
	int has[N_KEYS];
	struct stat st;
	struct bmlisa_profile p;
	*reboot = FALSE;
	if (strcmp(id, running.id) == 0) {
		snprintf(why, size, "%s is already running.", running.name);
		return FALSE;
	}
	if (!read_profile(id, &p))
		return no_such_profile(why, size);
	if (!read_settings(id, v, has)) {
		snprintf(why, size, "%s has no settings (bmlisa.cfg).", p.name);
		return FALSE;
	}
	bmlisa_hard_disk_path(has[K_HARD_DISK] ? v[K_HARD_DISK] : "", disk, sizeof disk);
	/* Main makes a blank hard disk if it has none, as without profiles. */
	if (disk[0] != '\0' && bmlisa_lisa_hard_disk_blocks(disk, NULL) == 0
	    && !(is_main(id) && stat(disk, &st) != 0)) {
		const char *slash = strrchr(disk, '/');
		snprintf(why, size, "Its hard disk, %.80s, isn't there or isn't a ProFile image.",
		         slash != NULL ? slash + 1 : disk);
		return FALSE;
	}
	if (!write_active(id))
		return cannot_write(why, size);
	printf("BMLisa: to profile %s\n", p.name);
	message[0] = '\0';
	if (bmlisa_choose_machine(has[K_MACHINE] ? v[K_MACHINE] : "") != bmlisa_machine()) {
		*reboot = TRUE;
		return TRUE;
	}
	running = p;
	if (!is_main(id)) {
		memcpy(values, v, sizeof values);
		memcpy(has_value, has, sizeof has_value);
	}
	bmlisa_profile_changed();
	return TRUE;
}

/* A folder for NAME that isn't there yet, as "office-system" or
   "office-system-2". */
static int new_id(const char *name, char id[PROFILE_ID_MAX + 1])
{
	char base[PROFILE_ID_MAX + 1], path[512];
	struct stat st;
	int n = 0, i;
	for (; *name != '\0' && n < PROFILE_ID_MAX - 3; name++) {
		if (*name >= 'A' && *name <= 'Z')
			base[n++] = *name - 'A' + 'a';
		else if ((*name >= 'a' && *name <= 'z') || (*name >= '0' && *name <= '9'))
			base[n++] = *name;
		else if (n > 0 && base[n - 1] != '-')
			base[n++] = '-';
	}
	while (n > 0 && base[n - 1] == '-')
		n--;
	base[n] = '\0';
	if (n == 0)
		strcpy(base, "profile");
	for (i = 1; i < 100; i++) {
		if (i == 1)
			snprintf(id, PROFILE_ID_MAX + 1, "%s", base);
		else
			snprintf(id, PROFILE_ID_MAX + 1, "%.*s-%d", PROFILE_ID_MAX - 3, base, i);
		profile_path(id, "", path, sizeof path);
		if (!is_main(id) && stat(path, &st) != 0)
			return TRUE;
	}
	return FALSE;
}

static void remove_files(const char *id)
{
	static const char *const files[] = {SETTINGS_FILE, PRAM_FILE, NAME_FILE};
	static const char *const ends[] = {"", ".bak", ".new"};
	char path[512], name[40];
	unsigned i, k;
	for (i = 0; i < sizeof files / sizeof files[0]; i++)
		for (k = 0; k < sizeof ends / sizeof ends[0]; k++) {
			snprintf(name, sizeof name, "%s%s", files[i], ends[k]);
			profile_path(id, name, path, sizeof path);
			unlink(path);
		}
	/* The folder stays if there is something else in it. */
	profile_path(id, "", path, sizeof path);
	rmdir(path);
}

/* Makes the folder and files of a new profile called NAME, with the settings
   V: its id in ID. */
static int make_profile(const char *name, const char *const v[N_KEYS],
                        char id[PROFILE_ID_MAX + 1], char *why, size_t size)
{
	char path[512];
	bmlisa_card_path(path, sizeof path, "", FOLDER);
	mkdir(path, 0777);
	if (!new_id(name, id))
		return cannot_write(why, size);
	profile_path(id, "", path, sizeof path);
	if (mkdir(path, 0777) != 0)
		return cannot_write(why, size);
	profile_path(id, NAME_FILE, path, sizeof path);
	if (!write_value(path, "name", name) || !write_settings(id, v)) {
		remove_files(id);
		return cannot_write(why, size);
	}
	return TRUE;
}

int bmlisa_profile_create(const char *name, char *why, size_t size)
{
	struct bmlisa_profile p;
	const char *v[N_KEYS], *floppy = bmlisa_floppy(0);
	char now[N_KEYS][256], path[512];
	int has[N_KEYS], k;
	if (!valid_name(name, why, size))
		return FALSE;
	/* What the Lisa runs with, whether it was set or not. A hard disk whose
	   USB stick was pulled out is still the setting's. */
	v[K_MACHINE] = bmlisa_machine_key(bmlisa_machine());
	v[K_HARD_DISK] = bmlisa_hard_disk()[0] != '\0' ? bmlisa_hard_disk()
	                                               : bmlisa_option("harddisk", "none");
	v[K_FLOPPY] = floppy != NULL ? floppy : "";
	v[K_MONITOR] = bmlisa_option("monitor", "white");
	for (k = 0; k < N_KEYS; k++) {
		if (strlen(v[k]) >= sizeof now[k]) {
			snprintf(why, size, "The path of a disk image is too long.");
			return FALSE;
		}
		strcpy(now[k], v[k]);
		v[k] = now[k];
		has[k] = TRUE;
	}
	snprintf(p.name, sizeof p.name, "%s", name);
	if (!make_profile(name, v, p.id, why, size))
		return FALSE;
	profile_path(p.id, PRAM_FILE, path, sizeof path);
	if (!write_active(p.id) || !bmlisa_lisa_move_parameter_memory(path)) {
		write_active(running.id);
		remove_files(p.id);
		return cannot_write(why, size);
	}
	running = p;
	memcpy(values, now, sizeof values);
	memcpy(has_value, has, sizeof has_value);
	message[0] = '\0';
	printf("BMLisa: new profile %s\n", p.name);
	return TRUE;
}

/* A profile's name for the image FILE: without its type, in plain characters,
   no longer than one can be. */
static void name_for_image(const char *file, int with_type, char name[PROFILE_NAME_MAX + 1])
{
	const char *dot = strrchr(file, '.');
	int length = dot != NULL && dot > file ? (int) (dot - file) : (int) strlen(file), n = 0, i;
	int type = with_type && file[length] != '\0' ? (int) strlen(file + length) : 0;
	if (type > 8)
		type = 0;
	for (i = 0; i < length && n < PROFILE_NAME_MAX - type; i++) {
		unsigned char c = file[i];
		if (c < ' ' || c > '~')
			c = '-';
		if (n > 0 || c != ' ')
			name[n++] = c;
	}
	while (n > 0 && name[n - 1] == ' ')
		n--;
	for (i = 0; i < type; i++) {
		unsigned char c = file[length + i];
		name[n++] = c < ' ' || c > '~' ? '-' : c;
	}
	name[n] = '\0';
	if (n == 0)
		strcpy(name, "Hard disk");
}

/* Whether NAME, for the hard disk image FILE in FOLDER, is another profile's
   (of the N in LIST) or would be another image's there too: profile.raw and
   profile.dc42. */
static int name_is_shared(const char *name, const char *file, const char *folder,
                          const struct bmlisa_profile *list, int n)
{
	struct dirent *e;
	DIR *dir;
	int shared = FALSE, i;
	for (i = 0; i < n; i++)
		if (strcasecmp(list[i].name, name) == 0)
			return TRUE;
	dir = opendir(folder);
	while (!shared && dir != NULL && (e = readdir(dir)) != NULL) {
		char other[PROFILE_NAME_MAX + 1], path[512];
		if (e->d_name[0] == '.' || strcmp(e->d_name, file) == 0)
			continue;
		name_for_image(e->d_name, FALSE, other);
		if (strcasecmp(other, name) != 0)
			continue;
		bmlisa_card_path(path, sizeof path, "disks", e->d_name);
		shared = bmlisa_lisa_hard_disk_blocks(path, NULL) != 0;
	}
	if (dir != NULL)
		closedir(dir);
	return shared;
}

int bmlisa_profiles_for_hard_disks(char *why, size_t size)
{
	static struct bmlisa_profile list[PROFILES_MAX];
	static char used[PROFILES_MAX][512];
	int n = bmlisa_profiles_list(list), made = 0, ok = TRUE, i;
	char folder[512], path[512];
	struct dirent *e;
	DIR *dir;
	for (i = 0; i < n; i++) {
		char v[N_KEYS][256];
		int has[N_KEYS];
		used[i][0] = '\0';
		if (read_settings(list[i].id, v, has))
			bmlisa_hard_disk_path(has[K_HARD_DISK] ? v[K_HARD_DISK] : "",
			                      used[i], sizeof used[i]);
	}
	bmlisa_card_path(folder, sizeof folder, "disks", "");
	dir = opendir(folder);
	while (ok && dir != NULL && n + made < PROFILES_MAX && (e = readdir(dir)) != NULL) {
		char name[PROFILE_NAME_MAX + 1], id[PROFILE_ID_MAX + 1];
		const char *v[N_KEYS] = {bmlisa_machine_key(bmlisa_machine()), path, "",
		                         bmlisa_option("monitor", "white")};
		/* The computer's own files ("._x", macOS's) aren't disks. */
		if (e->d_name[0] == '.')
			continue;
		bmlisa_card_path(path, sizeof path, "disks", e->d_name);
		for (i = 0; i < n && !(used[i][0] != '\0' && bmlisa_same_file(used[i], path)); i++)
			;
		if (i < n || strlen(path) >= sizeof values[0]
		    || bmlisa_lisa_hard_disk_blocks(path, NULL) == 0)
			continue;
		name_for_image(e->d_name, FALSE, name);
		if (name_is_shared(name, e->d_name, folder, list, n))
			name_for_image(e->d_name, TRUE, name);
		ok = make_profile(name, v, id, why, size);
		if (ok) {
			printf("BMLisa: new profile %s\n", name);
			made++;
		}
	}
	if (dir != NULL)
		closedir(dir);
	if (!ok)
		return -1;
	if (made > 0)
		snprintf(why, size, "%d new profile%s.", made, made == 1 ? "" : "s");
	else
		snprintf(why, size, "Every hard disk image in the disks folder has a profile already.");
	return made;
}

int bmlisa_profile_rename(const char *id, const char *name, char *why, size_t size)
{
	struct bmlisa_profile p;
	char path[512];
	if (is_main(id)) {
		snprintf(why, size, "Main keeps its name.");
		return FALSE;
	}
	if (!read_profile(id, &p))
		return no_such_profile(why, size);
	if (!valid_name(name, why, size))
		return FALSE;
	profile_path(id, NAME_FILE, path, sizeof path);
	if (!write_value(path, "name", name))
		return cannot_write(why, size);
	if (strcmp(id, running.id) == 0)
		snprintf(running.name, sizeof running.name, "%s", name);
	return TRUE;
}

int bmlisa_profile_delete(const char *id, char *why, size_t size)
{
	struct bmlisa_profile p;
	if (is_main(id) || strcmp(id, running.id) == 0) {
		snprintf(why, size, is_main(id) ? "Main can't be deleted."
		                                : "The running profile can't be deleted.");
		return FALSE;
	}
	if (!read_profile(id, &p))
		return no_such_profile(why, size);
	remove_files(id);
	if (read_profile(id, &p))
		return cannot_write(why, size);
	printf("BMLisa: deleted profile %s\n", id);
	return TRUE;
}
