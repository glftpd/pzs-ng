#include <ctype.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <fnmatch.h>

#include "race-file.h"

#include "objects.h"
#include "macros.h"

#ifdef _WITH_SS5
#include "constants.ss5.h"
#else
#include "constants.h"
#endif

#include "stats.h"
#include "zsfunctions.h"
#include "helpfunctions.h"

#ifndef _CRC_H_
#include "crc.h"
#endif

#include "../conf/zsconfig.h"
#include "../include/zsconfig.defaults.h"

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifndef HAVE_STRLCPY
# include "strl/strl.h"
#endif


/*
 * Modified	: 02.19.2002 Author	: Dark0n3
 * Modified	: 06.02.2005 by		: js
 * Description	: Creates directory where all race information will be
 * stored.
 */
void
maketempdir(char *path)
{
	char		full_path[PATH_MAX], *p;

	snprintf(full_path, PATH_MAX, "%s/%s", storage, path);

	/* fast path: parent directories already exist (uploads 2..N) */
	if (mkdir(full_path, 0777) == 0 || errno == EEXIST)
		return;

	/* work recursively */
	for (p = full_path; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			if (full_path[0] && mkdir(full_path, 0777) == -1 && errno != EEXIST)
				d_log("maketempdir: Failed to create tempdir (%s): %s\n", full_path, strerror(errno));
			*p = '/';
		}
	}

	/* the final entry */
	if (mkdir(full_path, 0777) == -1 && errno != EEXIST)
		d_log("maketempdir: Failed to create tempdir (%s): %s\n", full_path, strerror(errno));
}

static int read_racedata_chunk(int fd, RACEDATA *buf, size_t max_recs, size_t *out_recs, size_t *out_rem);
static int append_racedata(RACEDATA **arr, size_t *len, size_t *cap, const RACEDATA *rd);
static int rewrite_racedata(const char *path, const RACEDATA *recs, size_t count);

/*
 * Open-addressed FNV-1a string set and SFV lookup map, shared by readsfv(),
 * delete_sfv(), testfiles(), and copysfv() to avoid O(n^2) rescans.
 */
struct nameset {
	char		**slots;
	size_t		cap;
	size_t		len;
};

static uint32_t
name_hash(const char *s)
{
	uint32_t	h = 2166136261u;

	for (; *s; s++) {
		h ^= (unsigned char)*s;
		h *= 16777619u;
	}
	return h;
}

static int
nameset_grow(struct nameset *ns)
{
	size_t		new_cap;
	char		**new_slots;
	size_t		i, mask;

	if (ns->cap > SIZE_MAX / 2)
		return -1;
	new_cap = ns->cap ? ns->cap * 2 : 64;
	if (new_cap > SIZE_MAX / sizeof(*new_slots))
		return -1;
	new_slots = calloc(new_cap, sizeof(*new_slots));
	if (!new_slots)
		return -1;
	mask = new_cap - 1;
	for (i = 0; i < ns->cap; i++) {
		if (ns->slots[i]) {
			size_t idx = (size_t)name_hash(ns->slots[i]) & mask;

			while (new_slots[idx])
				idx = (idx + 1) & mask;
			new_slots[idx] = ns->slots[i];
		}
	}
	free(ns->slots);
	ns->slots = new_slots;
	ns->cap = new_cap;
	return 0;
}

static int
nameset_has(const struct nameset *ns, const char *name)
{
	size_t		mask, idx;

	if (!ns->cap)
		return 0;
	mask = ns->cap - 1;
	idx = (size_t)name_hash(name) & mask;
	while (ns->slots[idx]) {
		if (!strcmp(ns->slots[idx], name))
			return 1;
		idx = (idx + 1) & mask;
	}
	return 0;
}

/* returns 1 if already present, 0 if inserted, -1 on allocation failure */
static int
nameset_add(struct nameset *ns, const char *name)
{
	size_t		mask, idx;
	char		*copy;

	if (ns->len * 2 >= ns->cap && nameset_grow(ns) != 0)
		return -1;
	mask = ns->cap - 1;
	idx = (size_t)name_hash(name) & mask;
	while (ns->slots[idx]) {
		if (!strcmp(ns->slots[idx], name))
			return 1;
		idx = (idx + 1) & mask;
	}
	copy = strdup(name);
	if (!copy)
		return -1;
	ns->slots[idx] = copy;
	ns->len++;
	return 0;
}

static void
nameset_free(struct nameset *ns)
{
	size_t		i;

	for (i = 0; i < ns->cap; i++)
		free(ns->slots[i]);
	free(ns->slots);
	ns->slots = NULL;
	ns->cap = ns->len = 0;
}

/* two names get the same key when lenient_compare() says they match */
static char *
lenient_key(char *key, size_t size, const char *name)
{
#if (sfv_lenient)
	char		*p;
#endif

	strlcpy(key, name, size);
#if (sfv_cleanup_lowercase)
	strtolower(key);
#endif
#if (sfv_lenient)
	for (p = key; (p = strpbrk(p, " ,.-_")); p++)
		*p = '*';
#endif
	return key;
}

struct sfventry {
	char		*key;
	char		*fname;
	unsigned int	crc32;
};

struct sfvmap {
	struct sfventry	*slots;
	size_t		cap;
	size_t		len;
};

static int
sfvmap_grow(struct sfvmap *m)
{
	size_t		new_cap, i, mask;
	struct sfventry	*new_slots;

	if (m->cap > SIZE_MAX / 2)
		return -1;
	new_cap = m->cap ? m->cap * 2 : 64;
	if (new_cap > SIZE_MAX / sizeof(*new_slots))
		return -1;
	new_slots = calloc(new_cap, sizeof(*new_slots));
	if (!new_slots)
		return -1;
	mask = new_cap - 1;
	for (i = 0; i < m->cap; i++) {
		if (m->slots[i].key) {
			size_t idx = (size_t)name_hash(m->slots[i].key) & mask;

			while (new_slots[idx].key)
				idx = (idx + 1) & mask;
			new_slots[idx] = m->slots[i];
		}
	}
	free(m->slots);
	m->slots = new_slots;
	m->cap = new_cap;
	return 0;
}

static int
sfvmap_put(struct sfvmap *m, const char *key, const char *fname, unsigned int crc32)
{
	size_t		mask, idx;
	char		*kcopy, *fcopy;

	if (m->len * 2 >= m->cap && sfvmap_grow(m) != 0)
		return -1;
	mask = m->cap - 1;
	idx = (size_t)name_hash(key) & mask;
	while (m->slots[idx].key) {
		if (!strcmp(m->slots[idx].key, key)) {
			fcopy = strdup(fname);
			if (!fcopy)
				return -1;
			free(m->slots[idx].fname);
			m->slots[idx].fname = fcopy;
			m->slots[idx].crc32 = crc32;
			return 0;
		}
		idx = (idx + 1) & mask;
	}
	kcopy = strdup(key);
	fcopy = kcopy ? strdup(fname) : NULL;
	if (!kcopy || !fcopy) {
		free(kcopy);
		free(fcopy);
		return -1;
	}
	m->slots[idx].key = kcopy;
	m->slots[idx].fname = fcopy;
	m->slots[idx].crc32 = crc32;
	m->len++;
	return 0;
}

static const struct sfventry *
sfvmap_get(const struct sfvmap *m, const char *key)
{
	size_t		mask, idx;

	if (!m->cap)
		return NULL;
	mask = m->cap - 1;
	idx = (size_t)name_hash(key) & mask;
	while (m->slots[idx].key) {
		if (!strcmp(m->slots[idx].key, key))
			return &m->slots[idx];
		idx = (idx + 1) & mask;
	}
	return NULL;
}

static void
sfvmap_free(struct sfvmap *m)
{
	size_t		i;

	for (i = 0; i < m->cap; i++) {
		free(m->slots[i].key);
		free(m->slots[i].fname);
	}
	free(m->slots);
	m->slots = NULL;
	m->cap = m->len = 0;
}

/*
 * Modified	: 2002.01.16	Author	: Dark0n3
 * Modified	: 2011.08.10	by	: Sked
 * Description	: Reads crc for current file from preparsed sfv file.
 */
unsigned int
readsfv(const char *path, struct VARS *raceI, int getfcount)
{
	unsigned int	crc = 0;
	FILE		*sfvfile;
	DIR		*dir = NULL;
	struct nameset	present = { NULL, 0, 0 };
	int		present_ok = 1;
	char		key[NAMEMAX + 8];
	struct dirent	*dp;

	SFVDATA		sd;

	if (!(sfvfile = fopen(path, "r"))) {
		d_log("readsfv: Failed to open sfv (%s): %s\n", path, strerror(errno));
		return 0;
	}

	if (update_lock(raceI, 1, 0) <= 0) {
		d_log("readsfv: Lock is suggested removed. Will comply and exit\n");
		fclose(sfvfile);
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	raceI->misc.release_type = raceI->data_type;

	d_log("readsfv: Reading data from sfv for (%s)\n", raceI->file.name);

	if (getfcount) {
		dir = opendir(".");
		while (dir && present_ok && (dp = readdir(dir))) {
			if (nameset_add(&present, lenient_key(key, sizeof(key), dp->d_name)) < 0) {
				d_log("readsfv: out of memory indexing directory, falling back to scan\n");
				present_ok = 0;
			}
		}
	}

	raceI->total.files = 0;

	while (fread(&sd, sizeof(SFVDATA), 1, sfvfile)) {
		sd.fname[NAMEMAX - 1] = '\0';
		raceI->total.files++;

		if (lenient_compare(raceI->file.name, sd.fname)) {
			d_log("readsfv: crc read from sfv-file (%s): %.8x\n", sd.fname, (unsigned int)sd.crc32);
			crc = (unsigned int)sd.crc32;
			strlcpy(raceI->file.unlink, sd.fname, sizeof(raceI->file.unlink));
		}

		if (getfcount && (present_ok ? nameset_has(&present, lenient_key(key, sizeof(key), sd.fname)) : (findfile(dir, sd.fname) != NULL)))
			raceI->total.files_missing--;
	}

	nameset_free(&present);
	if (dir)
		closedir(dir);
	fclose(sfvfile);

	raceI->total.files_missing += raceI->total.files;

	if (raceI->total.files_missing < 0) {
		d_log("readsfv: GAKK! raceI->total.files_missing %d < 0\n", raceI->total.files_missing);
		raceI->total.files_missing = 0;
	}

	return crc;
}

/*
 * Gets the first filename from the sfvdata and returns it. This should be freed later.
 */
char *
get_first_filename_from_sfvdata(const char *sfvdatafile)
{
	char	*firstfile;
	FILE	*sfvfile;
	SFVDATA	sd;

	if (!(sfvfile = fopen(sfvdatafile, "r"))) {
		d_log("readsfv: Failed to open sfv (%s): %s\n", sfvdatafile, strerror(errno));
		return 0;
	}

	if (fread(&sd, sizeof(SFVDATA), 1, sfvfile) != 1) {
		d_log("readsfv: No entries in sfv (%s)\n", sfvdatafile);
		fclose(sfvfile);
		return 0;
	}
	fclose(sfvfile);

	sd.fname[NAMEMAX - 1] = '\0';
	{
		size_t len = strlen(sd.fname) + 1;
		firstfile = ng_malloc(len, 0, 1);
		memcpy(firstfile, sd.fname, len);
	}

	return firstfile;
}

void
update_sfvdata(const char *path, const char *fname, const unsigned int crc)
{
	int		fd, count;

	SFVDATA		sd;

	if ((fd = open(path, O_RDWR, 0666)) == -1) {
		d_log("update_sfvdata: Failed to open sfvdata (%s): %s\n", path, strerror(errno));
		return;
	}

	sd.crc32 = crc;
	count = 0;
	while (read(fd, &sd, sizeof(SFVDATA))) {
		if (!strcasecmp(fname, sd.fname)) {
			sd.crc32 = crc;
			break;
		}
		count++;
	}

	lseek(fd, sizeof(SFVDATA) * count, SEEK_SET);
	if (write(fd, &sd, sizeof(SFVDATA)) != sizeof(SFVDATA))
		d_log("update_sfvdata: write failed: %s\n", strerror(errno));
	close(fd);
}

/*
 * Modified	: 01.16.2002 Author	: Dark0n3
 *
 * Description	: Deletes all -missing files with preparsed sfv.
 */
void
delete_sfv(const char *path, struct VARS *raceI)
{
	char		missing_fname[NAMEMAX + 8], key[NAMEMAX + 8];
	FILE		*sfvfile;
	DIR		*dir;
	struct dirent	*dp;
	struct nameset	targets = { NULL, 0, 0 };
	int		targets_ok = 1;

	SFVDATA		sd;

	if (!(sfvfile = fopen(path, "r"))) {
		d_log("delete_sfv: Couldn't fopen %s: %s\n", path, strerror(errno));
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	while (fread(&sd, sizeof(SFVDATA), 1, sfvfile)) {
		sd.fname[NAMEMAX - 1] = '\0';
		snprintf(missing_fname, sizeof(missing_fname), "%s-missing", sd.fname);
		strtolower(missing_fname);
		if (targets_ok && nameset_add(&targets, missing_fname) < 0) {
			d_log("delete_sfv: out of memory indexing missing markers, falling back\n");
			targets_ok = 0;
		}
	}

	if (targets_ok) {
		if ((dir = opendir(".")) != NULL) {
			while ((dp = readdir(dir))) {
				strlcpy(key, dp->d_name, sizeof(key));
				strtolower(key);
				if (nameset_has(&targets, key) && unlink(dp->d_name) < 0)
					d_log("delete_sfv: Couldn't unlink missing-indicator '%s': %s\n", dp->d_name, strerror(errno));
			}
			closedir(dir);
		}
	} else {
		char *f = NULL;

		rewind(sfvfile);
		while (fread(&sd, sizeof(SFVDATA), 1, sfvfile)) {
			sd.fname[NAMEMAX - 1] = '\0';
			snprintf(missing_fname, sizeof(missing_fname), "%s-missing", sd.fname);
			if ((f = findfilename(missing_fname, f, raceI))) {
				if (unlink(f) < 0)
					d_log("delete_sfv: Couldn't unlink missing-indicator '%s': %s\n", f, strerror(errno));
			}
		}
		ng_free(f);
	}

	nameset_free(&targets);
	fclose(sfvfile);
}

/*
 * Modified	: 01.16.2002 Author	: Dark0n3
 *
 * Description	: Reads name of old race leader and writes name of new leader
 * 		  into temporary file.
 *
 */
void
read_write_leader(const char *path, struct VARS *raceI, struct USERINFO *userI)
{
	int		fd;
	struct stat	sb;

	if ((fd = open(path, O_CREAT | O_RDWR, 0666)) == -1) {
		d_log("read_write_leader: open(%s): %s\n", path, strerror(errno));
		return;
	}

	if (update_lock(raceI, 1, 0) <= 0) {
		d_log("read_write_leader: Lock is suggested removed. Will comply and exit\n");
		close(fd);
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	fstat(fd, &sb);

	if (sb.st_size == 0) {
		*raceI->misc.old_leader = '\0';
	} else {
		ssize_t nread = read(fd, &raceI->misc.old_leader, 24);
		if (nread == -1) {
			d_log("read_write_leader: read() failed: %s\n", strerror(errno));
		} else if (nread == 24 && sb.st_size >= 24 && memcmp(raceI->misc.old_leader, userI->name, 24) == 0) {
			close(fd);
			return;
		}
		lseek(fd, 0L, SEEK_SET);
	}

	if (write(fd, userI->name, 24) != 24)
		d_log("read_write_leader: write failed: %s\n", strerror(errno));

	close(fd);
}

#if (sfv_lenient || sfv_cleanup_lowercase)
static void
unlink_missing_indexed(const char *s, const struct sfvmap *markers)
{
	char		missing[NAMEMAX + 8], bad[NAMEMAX + 4], key[NAMEMAX + 8];
	int		need_missing, need_bad;
	const struct sfventry *e;

	snprintf(missing, sizeof(missing), "%s-missing", s);
	need_missing = (unlink(missing) != 0);
#if (sfv_cleanup_lowercase)
	if (need_missing) {
		strtolower(missing);
		need_missing = (unlink(missing) != 0);
	}
#endif

	snprintf(bad, sizeof(bad), "%s.bad", s);
	need_bad = (unlink(bad) != 0);
#if (sfv_cleanup_lowercase)
	if (need_bad) {
		strtolower(bad);
		need_bad = (unlink(bad) != 0);
	}
#endif

	if (need_missing && markers->len) {
		e = sfvmap_get(markers, lenient_key(key, sizeof(key), missing));
		if (e)
			unlink(e->fname);
	}
	if (need_bad && markers->len) {
		e = sfvmap_get(markers, lenient_key(key, sizeof(key), bad));
		if (e)
			unlink(e->fname);
	}
}
#endif

/*
 * Modified	: 01.16.2002 Author	: Dark0n3
 *
 * Description	: Goes through all untested files and compares crc of file
 * with one that is reported in sfv.
 *
 */
void
testfiles(struct LOCATIONS *locations, struct VARS *raceI, int rstatus)
{
	int		fd, sfv_ok = 1, had_short = 0;
	char		*ext, target[PATH_MAX], real_file[PATH_MAX], key[NAMEMAX + 8];
	FILE		*sfvfile;
	unsigned int	Tcrc;
	struct stat	filestat;
	time_t		timenow;
	RACEDATA	buf[64], *recs = NULL;
	SFVDATA		sd;
	struct sfvmap	sfv = { NULL, 0, 0 };
#if (sfv_lenient || sfv_cleanup_lowercase)
	struct sfvmap	markers = { NULL, 0, 0 };
	int		markers_ok = 0;
#endif
	size_t		nrecs = 0, cap = 0, chunk_recs, rem, i, kept = 0;

	/* create if it doesn't exist yet and don't truncate if it does */
	if ((fd = open(locations->race, O_CREAT | O_RDWR, 0666)) == -1) {
		d_log("testfiles: open(%s): %s\n", locations->race, strerror(errno));
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	for (;;) {
		if (read_racedata_chunk(fd, buf, 64, &chunk_recs, &rem) == -1) {
			d_log("testfiles: read(%s): %s\n", locations->race, strerror(errno));
			close(fd);
			free(recs);
			remove_lock(raceI);
			exit(EXIT_FAILURE);
		}
		for (i = 0; i < chunk_recs; i++) {
			buf[i].fname[NAMEMAX - 1] = '\0';
			if (append_racedata(&recs, &nrecs, &cap, &buf[i]) != 0) {
				d_log("testfiles: out of memory\n");
				close(fd);
				free(recs);
				remove_lock(raceI);
				exit(EXIT_FAILURE);
			}
		}
		if (rem != 0) {
			had_short = 1;
			break;
		}
		if (chunk_recs == 0)
			break;
	}
	close(fd);

	strlcpy(real_file, raceI->file.name, sizeof(real_file));

	if (rstatus)
		printf("\n");

	if (nrecs > 0 && (sfvfile = fopen(locations->sfv, "r"))) {
		raceI->misc.release_type = raceI->data_type;
		while (fread(&sd, sizeof(SFVDATA), 1, sfvfile)) {
			sd.fname[NAMEMAX - 1] = '\0';
			if (sfv_ok && sfvmap_put(&sfv, lenient_key(key, sizeof(key), sd.fname), sd.fname, (unsigned int)sd.crc32) != 0) {
				d_log("testfiles: out of memory indexing sfvdata, falling back to readsfv\n");
				sfv_ok = 0;
			}
		}
		fclose(sfvfile);
	}

#if (sfv_lenient || sfv_cleanup_lowercase)
	if (nrecs > 0) {
		DIR *mdir = opendir(".");
		if (mdir) {
			struct dirent *mdp;
			markers_ok = 1;
			while ((mdp = readdir(mdir))) {
				size_t dlen = strlen(mdp->d_name);
				if ((dlen > 8 && strcasecmp(mdp->d_name + dlen - 8, "-missing") == 0) ||
				    (dlen > 4 && strcasecmp(mdp->d_name + dlen - 4, ".bad") == 0)) {
					if (sfvmap_put(&markers, lenient_key(key, sizeof(key), mdp->d_name), mdp->d_name, 0) != 0) {
						markers_ok = 0;
						break;
					}
				}
			}
			closedir(mdir);
		}
	}
#endif

	for (i = 0; i < nrecs; i++) {
		RACEDATA rd = recs[i];

		if (update_lock(raceI, 1, 0) <= 0) {
			d_log("testfiles: Lock is suggested removed. Will comply and exit\n");
			sfvmap_free(&sfv);
#if (sfv_lenient || sfv_cleanup_lowercase)
			sfvmap_free(&markers);
#endif
			free(recs);
			remove_lock(raceI);
			exit(EXIT_FAILURE);
		}
		ext = find_last_of(rd.fname, ".");
		if (*ext == '.')
			ext++;
		strlcpy(raceI->file.name, rd.fname, NAME_MAX);
		if (sfv_ok) {
			const struct sfventry *e = sfvmap_get(&sfv, lenient_key(key, sizeof(key), rd.fname));

			if (e) {
				Tcrc = e->crc32;
				strlcpy(raceI->file.unlink, e->fname, sizeof(raceI->file.unlink));
			} else {
				Tcrc = 0;
			}
		} else {
			Tcrc = readsfv(locations->sfv, raceI, 0);
		}
		timenow = time(NULL);
		memset(&filestat, 0, sizeof(filestat));
		stat(rd.fname, &filestat);
		if (fileexists(rd.fname)) {
			d_log("testfiles: Processing %s\n", rd.fname);
			if (S_ISDIR(filestat.st_mode))
				rd.status = F_IGNORED;
			else if (rd.crc32 != 0 && Tcrc == rd.crc32)
				rd.status = F_CHECKED;
			else if (rd.crc32 != 0 && strcomp(ignored_types, ext))
				rd.status = F_IGNORED;
			else if (rd.crc32 != 0 && Tcrc == 0 && (strcomp(allowed_types, ext) && !matchpath(allowed_types_exemption_dirs, locations->path)))
				rd.status = F_IGNORED;
			else if ((rd.crc32 != 0) && (Tcrc != rd.crc32) &&
					  (strcomp(allowed_types, ext) &&
					   !matchpath(allowed_types_exemption_dirs, locations->path)))
				rd.status = F_IGNORED;
			else if ((rd.crc32 == 0) && strcomp(allowed_types, ext))
				rd.status = F_IGNORED;
			else if ((timenow == filestat.st_ctime) && (filestat.st_mode & 0111)) {
				d_log("testfiles: Looks like this file (%s) is in the process of being uploaded. Ignoring.\n", rd.fname);
				rd.status = F_IGNORED;
				create_missing(rd.fname);
			}
		} else if (snprintf(target, sizeof(target), "%s.bad", rd.fname) > 4 && fileexists(target)) {
       	                d_log("testfiles: File doesnt exist (%s), bad version of it does, keeping it marked as bad.\n", rd.fname);
			rd.status = F_BAD;
			if (rstatus)
				printf("File: %s BAD!\n", rd.fname);
		} else {
                        d_log("testfiles: File doesnt exist (%s), marking as missing.\n", rd.fname);
			rd.status = F_MISSING;
			if (rstatus)
				printf("File: %s MISSING!\n", rd.fname);
		}

		if (rd.status == F_MISSING || rd.status == F_NOTCHECKED) {
			if (rd.status == F_NOTCHECKED) {
				d_log("testfiles: Marking file (%s) as bad and removing it.\n", rd.fname);
				mark_as_bad(rd.fname);
				if (fileexists(rd.fname))
					unlink(rd.fname);
				rd.status = F_BAD;
				if (rstatus)
					printf("File: %s FAILED!\n", rd.fname);

			}
#if ( create_missing_files )
			if (Tcrc != 0)
				create_missing(rd.fname);
#endif

#if (enable_unduper_script == TRUE)
			if (!fileexists(unduper_script)) {
				d_log("Failed to undupe '%s' - '%s' does not exist.\n", rd.fname, unduper_script);
			} else {
				_err_file_banned(rd.fname, NULL);
				if (execute_hook(unduper_script, rd.fname) == 0)
					d_log("testfiles: undupe of %s successful (%s).\n", rd.fname, unduper_script);
				else
					d_log("testfiles: undupe of %s failed (%s).\n", rd.fname, unduper_script);
			}
#endif
		}

		if (rd.status != F_MISSING) {
			recs[kept++] = rd;
			if (rd.status != F_BAD && !((timenow == filestat.st_ctime) && (filestat.st_mode & 0111))) {
#if (sfv_lenient || sfv_cleanup_lowercase)
				if (markers_ok)
					unlink_missing_indexed(rd.fname, &markers);
				else
#endif
					unlink_missing(rd.fname);
			}
		}
	}

	if (nrecs > 0 || had_short) {
		if (rewrite_racedata(locations->race, recs, kept) != 0)
			d_log("testfiles: rewrite(%s): %s\n", locations->race, strerror(errno));
	}

	sfvmap_free(&sfv);
#if (sfv_lenient || sfv_cleanup_lowercase)
	sfvmap_free(&markers);
#endif
	free(recs);
	strlcpy(raceI->file.name, real_file, sizeof(raceI->file.name));
	raceI->total.files = raceI->total.files_missing = 0;
	d_log("testfiles: finished checking\n");
}

/*
 * Modified	: 01.20.2002 Author	: Dark0n3
 *
 * Description	: Parses file entries from sfv file and store them in a file.
 *
 * Todo		: Add dupefile remover.
 *
 * Totally rewritten by js on 08.02.2005
 */
int
copysfv(const char *source, const char *target, struct VARS *raceI)
{
	int		outfd, i, retval = 0;
	FILE		*outfp = NULL;
	short int	music, rars, video, others, type;

	char		*ptr, fbuf[2048];
	FILE		*insfv;

	DIR		*dir;

	SFVDATA		sd;

#if ( sfv_dupecheck == TRUE )
	struct nameset	seen = { NULL, 0, 0 };		/* names already in the sfv data */
#endif
#if ( create_missing_files == TRUE )
	struct nameset	present = { NULL, 0, 0 };	/* lenient keys of the files in the dir */
	int		present_ok = 1;
	char		key[NAMEMAX + 8], missing[NAMEMAX + 8];
	struct dirent	*dp;
#endif

#if ( sfv_cleanup == TRUE )
	int		tmpfd;
	FILE		*tmpfp = NULL;

	if ((tmpfd = open(".tmpsfv", O_CREAT | O_TRUNC | O_RDWR | O_NOFOLLOW, 0644)) == -1)
		d_log("copysfv: open(.tmpsfv): %s\n", strerror(errno));
	else if ((tmpfp = fdopen(tmpfd, "w")) == NULL) {
		d_log("copysfv: fdopen(.tmpsfv): %s\n", strerror(errno));
		close(tmpfd);
		tmpfd = -1;
	}
#endif

	if ((insfv = fopen(source, "r")) == NULL) {
		d_log("copysfv: fopen(%s): %s\n", source, strerror(errno));
#if ( sfv_cleanup == TRUE )
		if (tmpfp)
			fclose(tmpfp);
		unlink(".tmpsfv");
#endif
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	if ((outfd = open(target, O_CREAT | O_TRUNC | O_RDWR, 0666)) == -1 ||
	    (outfp = fdopen(outfd, "wb")) == NULL) {
		d_log("copysfv: open(%s): %s\n", target, strerror(errno));
		if (outfd != -1)
			close(outfd);
		fclose(insfv);
#if ( sfv_cleanup == TRUE )
		if (tmpfp)
			fclose(tmpfp);
		unlink(".tmpsfv");
#endif
		unlink(target);
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	video = music = rars = others = type = 0;

	dir = opendir(".");

	if (update_lock(raceI, 1, 0) <= 0) {
		d_log("copysfv: Lock is suggested removed. Will comply and exit\n");
		fclose(insfv);
		if (dir)
			closedir(dir);
#if ( sfv_cleanup == TRUE )
		if (tmpfp)
			fclose(tmpfp);
		unlink(".tmpsfv");
#endif
		fclose(outfp);
		unlink(target);
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

#if ( create_missing_files == TRUE )
	while (dir && present_ok && (dp = readdir(dir))) {
		if (nameset_add(&present, lenient_key(key, sizeof(key), dp->d_name)) < 0) {
			d_log("copysfv: out of memory indexing directory, falling back to directory scan\n");
			present_ok = 0;
		}
	}
#endif

	while ((fgets(fbuf, sizeof(fbuf), insfv))) {

		tailstrip_chars(fbuf, WHITESPACE_STR);
		ptr = prestrip_chars(fbuf, WHITESPACE_STR);
		if (ptr != fbuf)
			d_log("copysfv: prestripped whitespaces (%d chars)\n", ptr - fbuf);

		/* check if ; appears at start of line */
		if ((ptr == find_first_of(ptr, ";"))) {
#if ( sfv_cleanup == TRUE && sfv_cleanup_comments == FALSE )
			/* comments can be written away immediately to .tmpsfv */
			if (tmpfp) {
#if (sfv_cleanup_crlf == TRUE )
				if (fprintf(tmpfp, "%s\r\n", ptr) < 0)
					d_log("copysfv: write of comment failed: %s\n", strerror(errno));
#else
				if (fprintf(tmpfp, "%s\n", ptr) < 0)
					d_log("copysfv: write of comment failed: %s\n", strerror(errno));
#endif
			}
#endif
			/* clear comment to prevent further processing */
			*ptr = '\0';
		}

		if (strlen(ptr) == 0)
			continue;

#if (sfv_cleanup_lowercase == TRUE)
		for (; *ptr; ptr++)
			*ptr = tolower(*ptr);
#endif
		sd.crc32 = 0;
		bzero(sd.fname, sizeof(sd.fname));
		if ((ptr = find_last_of(fbuf, " \t"))) {

			/* pass the " \t" */
			ptr++;

			/* what we have now is hopefully a crc */
			for (i = 0; isxdigit(*ptr) != 0; i++)
				ptr++;

			ptr -= i;
			if (i > 8 || i < 6) {
				/* we didn't get an 8 digit crc number */
#if (sfv_cleanup == TRUE)
				/* do stuff  */
				d_log("copysfv: We did not get a 8 digit crc number for %s - trying to continue anyway\n", sd.fname);
#else
				retval = 1;
				goto END;
#endif
			} else {
				sd.crc32 = hexstrtodec(ptr);

				/* cut off crc string */
				*ptr = '\0';

				/* nobody should be stupid enough to have spaces
				 * at the end of the file name */
				tailstrip_chars(fbuf, WHITESPACE_STR);
			}

		} else {
			/* we have a filename only. */
#if (sfv_cleanup == TRUE)
			/* do stuff  */
			d_log("copysfv: We did not find a crc number for %s - trying to continue anyway\n", sd.fname);
#else
			retval = 1;
			goto END;
#endif
		}

		/* we assume what's left is a filename */
		ptr = prestrip_chars(fbuf, WHITESPACE_STR);
		if (ptr != fbuf)
			d_log("copysfv: prestripped whitespaces (%d chars)\n", ptr - fbuf);

#if (allow_slash_in_sfv == TRUE)
		if (ptr != find_last_of(ptr, "/")) {
			ptr = find_last_of(ptr, "/") + 1;
			d_log("copysfv: found '/' in filename - adjusting.\n");
		}
		if (ptr != find_last_of(ptr, "\\")) {
			ptr = find_last_of(ptr, "\\") + 1;
			d_log("copysfv: found '\\' in filename - adjusting.\n");
		}
#endif
		if (strlen(ptr) > 0 && strlen(ptr) < NAME_MAX-9 ) {
			strlcpy(sd.fname, ptr, NAME_MAX-9);

			if (sd.fname != find_last_of(sd.fname, "\t") || sd.fname != find_last_of(sd.fname, "\\") || sd.fname != find_last_of(sd.fname, "/")) {
				d_log("copysfv: found '/', '\\' or <TAB> as part of filename in sfv - logging file as bad.\n");
				retval = 1;
				break;
			}

			if (sd.crc32 == 0) {
#if (sfv_calc_single_fname == TRUE || create_missing_sfv == TRUE)
				sd.crc32 = match_lenient(dir, sd.fname);
				d_log("copysfv: Got filename (%s) without crc, calculated to %X.\n", sd.fname, sd.crc32);
#else
				d_log("copysfv: Got filename (%s) without crc - ignoring file.\n", sd.fname);
				continue;
#endif
			}


			/* get file extension */
			ptr = find_last_of(fbuf, ".");
			if (*ptr == '.')
				ptr++;

			if (!strcomp(ignored_types, ptr) && !(strcomp(allowed_types, ptr) && !matchpath(allowed_types_exemption_dirs, raceI->misc.current_path)) && !strcomp("sfv", ptr) && !strcomp("nfo", ptr)) {

#if ( sfv_dupecheck == TRUE )
				{
					int dup = nameset_add(&seen, sd.fname);

					if (dup > 0)
						continue;
					if (dup < 0)
						d_log("copysfv: out of memory tracking sfv duplicates\n");
				}
#endif

				d_log("copysfv:  File in sfv: '%s' (%x)\n", sd.fname, sd.crc32);

#if ( sfv_cleanup == TRUE )
				/* write good stuff to .tmpsfv */
				if (tmpfp) {
#if (sfv_cleanup_crlf == TRUE )
					if (fprintf(tmpfp, "%s %.8x\r\n", sd.fname, sd.crc32) < 0)
						d_log("copysfv: write failed: %s\n", strerror(errno));
#else
					if (fprintf(tmpfp, "%s %.8x\n", sd.fname, sd.crc32) < 0)
						d_log("copysfv: write failed: %s\n", strerror(errno));
#endif
				}
#endif

				if (strcomp(audio_types, ptr))
					music++;
				else if (israr(ptr))
					rars++;
				else if (strcomp(video_types, ptr))
					video++;
				else
					others++;

#if ( create_missing_files == TRUE )
				if (!(present_ok ? nameset_has(&present, lenient_key(key, sizeof(key), sd.fname)) : (findfile(dir, sd.fname) != NULL)) && !(matchpath(allowed_types_exemption_dirs, raceI->misc.current_path) && strcomp(allowed_types, ptr))) {
					create_missing(sd.fname);
					/* a later line may name the marker itself */
					if (present_ok) {
						snprintf(missing, sizeof(missing), "%s-missing", sd.fname);
						if (nameset_add(&present, lenient_key(key, sizeof(key), missing)) < 0) {
							d_log("copysfv: out of memory tracking missing marker, falling back to directory scan\n");
							present_ok = 0;
						}
					}
				}
#endif

				if (fwrite(&sd, sizeof(SFVDATA), 1, outfp) != 1)
					d_log("copysfv: write failed: %s\n", strerror(errno));
			}
		}
	}

	if (music > rars) {
		if (video > music)
			type = (video >= others ? RTYPE_VIDEO : RTYPE_OTHER);
		else
			type = (music >= others ? RTYPE_AUDIO : RTYPE_OTHER);
	} else {
		if (video > rars)
			type = (video >= others ? RTYPE_VIDEO : RTYPE_OTHER);
		else
			type = (rars >= others ? RTYPE_RAR : RTYPE_OTHER);
	}

#if ( sfv_cleanup == FALSE )
END:
#endif
#if ( sfv_cleanup == TRUE )
	if (tmpfp) {
		/* Rewrite <source> in place instead of rename()ing .tmpsfv over
		 * it: the inode must survive, since the ftpd may still hold an fd
		 * on it (fluffer stamps the owner xattr through that fd after we
		 * return) and any xattrs already on it must stay.
		 * Only ever write to the very file we parsed: no symlink, no
		 * hardlinked or swapped-in inode - else leave the sfv uncleaned.
		 * The same if .tmpsfv is incomplete (disk full, quota). */
		int	srcfd;
		ssize_t	n;
		struct stat	sin, sout;

		if (fflush(tmpfp) != 0 || ferror(tmpfp)) {
			d_log("copysfv: could not write all of .tmpsfv - sfv left uncleaned\n");
		} else if ((srcfd = open(source, O_WRONLY | O_NOFOLLOW)) == -1) {
			d_log("copysfv: open(%s): %s - sfv left uncleaned\n", source, strerror(errno));
		} else if (fstat(fileno(insfv), &sin) == -1 || fstat(srcfd, &sout) == -1 ||
			   !S_ISREG(sout.st_mode) || sout.st_nlink != 1 ||
			   sin.st_dev != sout.st_dev || sin.st_ino != sout.st_ino ||
			   ftruncate(srcfd, 0) == -1) {
			d_log("copysfv: %s is not a plain single-link file (or changed) - sfv left uncleaned\n", source);
			close(srcfd);
		} else {
			lseek(tmpfd, 0, SEEK_SET);
			while ((n = read(tmpfd, fbuf, sizeof(fbuf))) > 0)
				if (write(srcfd, fbuf, n) != n) {
					d_log("copysfv: write(%s): %s\n", source, strerror(errno));
					break;
				}
			close(srcfd);
		}
		fclose(tmpfp);
		unlink(".tmpsfv");
	}
#endif

#if ( sfv_dupecheck == TRUE )
	nameset_free(&seen);
#endif
#if ( create_missing_files == TRUE )
	nameset_free(&present);
#endif
	if (dir)
		closedir(dir);
	fclose(outfp);
	fclose(insfv);
	if (update_lock(raceI, 1, type) <= 0) {
		d_log("copysfv: Lock is suggested removed. Will comply and exit\n");
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}
	raceI->data_type = type;
	return retval;
}

static int
index_cmp(const void *a, const void *b)
{
	const char *const *sa = a;
	const char *const *sb = b;
	int		d = strcasecmp(*sa, *sb);

	return d ? d : strcmp(*sa, *sb);
}

/*
 * Modified	: 01.17.2002 Author	: Dark0n3
 *
 * Description	: Creates a file that contains list of files in release in
 * alphabetical order.
 */
void
create_indexfile(const char *racefile, struct VARS *raceI, char *f)
{
	int		fd;
	FILE		*r;
	size_t		i, c = 0, cap = 0;
	char		**fnames = NULL;
	RACEDATA	rd;

	if ((fd = open(racefile, O_RDONLY)) == -1) {
		d_log("create_indexfile: open(%s): %s\n", racefile, strerror(errno));
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	if (update_lock(raceI, 1, 0) <= 0) {
		d_log("create_indexfile: Lock is suggested removed. Will comply and exit\n");
		close(fd);
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	/* Read filenames from race file */
	while (read(fd, &rd, sizeof(RACEDATA)) == sizeof(RACEDATA)) {
		if (rd.status == F_CHECKED) {
			const char	*nul = memchr(rd.fname, '\0', sizeof(rd.fname));
			size_t		len = nul ? (size_t)(nul - rd.fname) : sizeof(rd.fname);
			char		*copy;

			if (len >= NAME_MAX)
				len = NAME_MAX - 1;
			if (c == cap) {
				size_t	new_cap;
				char	**grown;

				if (cap > SIZE_MAX / 2) {
					d_log("create_indexfile: too many entries\n");
					goto out_err;
				}
				new_cap = cap ? cap * 2 : 64;
				if (new_cap > SIZE_MAX / sizeof(*grown)) {
					d_log("create_indexfile: too many entries\n");
					goto out_err;
				}
				grown = realloc(fnames, new_cap * sizeof(*grown));
				if (!grown) {
					d_log("create_indexfile: out of memory\n");
					goto out_err;
				}
				fnames = grown;
				cap = new_cap;
			}
			copy = malloc(len + 1);
			if (!copy) {
				d_log("create_indexfile: out of memory\n");
				goto out_err;
			}
			memcpy(copy, rd.fname, len);
			copy[len] = '\0';
			fnames[c++] = copy;
		}
	}
	close(fd);
	fd = -1;

	if (c > 1)
		qsort(fnames, c, sizeof(*fnames), index_cmp);

	/* Write to file and free memory */
	if ((r = fopen(f, "w"))) {
		for (i = 0; i < c; i++)
			fprintf(r, "%s\n", fnames[i]);
		fclose(r);
	}

out_err:
	if (fd != -1)
		close(fd);
	for (i = 0; i < c; i++)
		free(fnames[i]);
	free(fnames);
}

/*
 * Modified	: 01.16.2002 Author	: Dark0n3
 *
 * Description	: Marks file as deleted.
 *
 * Obsolete?
 */
short int
clear_file(const char *path, char *f)
{
	int		n = 0, count = 0, retval = -1;
	FILE           *file;

	RACEDATA	rd;

	if ((file = fopen(path, "r+"))) {
		while (fread(&rd, sizeof(RACEDATA), 1, file)) {
#if (sfv_cleanup_lowercase)
			if (sizeof(rd.fname) && strncasecmp(rd.fname, f, NAME_MAX) == 0) {
#else
			if (sizeof(rd.fname) && strncmp(rd.fname, f, NAME_MAX) == 0) {
#endif
				rd.status = F_DELETED;
				fseek(file, sizeof(RACEDATA) * count, SEEK_SET);
				if ((retval = fwrite(&rd, sizeof(RACEDATA), 1, file)) != 1)
					d_log("clear_file: write failed (%d != %d): %s\n", sizeof(RACEDATA), retval, strerror(errno));
				n++;
			}
			count++;
		}
		fclose(file);
	}

	return n;
}

/*
 * Read up to max_recs complete RACEDATA records into buf.
 * Sets *out_recs to the number of complete records read and *out_rem to any
 * trailing partial bytes at EOF. Returns 0 on success, -1 on read error.
 */
static int
read_racedata_chunk(int fd, RACEDATA *buf, size_t max_recs, size_t *out_recs, size_t *out_rem)
{
	unsigned char	*p = (unsigned char *)buf;
	size_t		want = max_recs * sizeof(RACEDATA);
	size_t		got = 0;

	while (got < want) {
		ssize_t r = read(fd, p + got, want - got);

		if (r < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (r == 0)
			break;
		got += (size_t)r;
	}
	*out_recs = got / sizeof(RACEDATA);
	*out_rem = got % sizeof(RACEDATA);
	return 0;
}

static int
append_racedata(RACEDATA **arr, size_t *len, size_t *cap, const RACEDATA *rd)
{
	if (*len == *cap) {
		size_t		new_cap;
		RACEDATA	*grown;

		if (*cap > SIZE_MAX / 2)
			return -1;
		new_cap = *cap ? *cap * 2 : 64;
		if (new_cap > SIZE_MAX / sizeof(*grown))
			return -1;
		grown = realloc(*arr, new_cap * sizeof(*grown));
		if (!grown)
			return -1;
		*arr = grown;
		*cap = new_cap;
	}
	(*arr)[(*len)++] = *rd;
	return 0;
}

static int
rewrite_racedata(const char *path, const RACEDATA *recs, size_t count)
{
	char			tmppath[PATH_MAX];
	const unsigned char	*p = (const unsigned char *)recs;
	size_t			left = count * sizeof(RACEDATA);
	int			fd;

	if ((size_t)snprintf(tmppath, sizeof(tmppath), "%s.tmp.%ld", path, (long)getpid()) >= sizeof(tmppath)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	if ((fd = open(tmppath, O_CREAT | O_TRUNC | O_WRONLY, 0666)) == -1)
		return -1;
	while (left > 0) {
		ssize_t w = write(fd, p, left);

		if (w < 0) {
			if (errno == EINTR)
				continue;
			close(fd);
			unlink(tmppath);
			return -1;
		}
		p += (size_t)w;
		left -= (size_t)w;
	}
	if (close(fd) != 0) {
		unlink(tmppath);
		return -1;
	}
	if (rename(tmppath, path) != 0) {
		unlink(tmppath);
		return -1;
	}
	return 0;
}

/*
 * Modified	: 02.19.2002 Author	: Dark0n3
 *
 * Description	: Reads current race statistics from fixed format file.
 * 				: "path" is the location of a racedata file.
 */
void
readrace(const char *path, struct VARS *raceI, struct USERINFO **userI, struct GROUPINFO **groupI)
{
	int		fd;
	RACEDATA	buf[64];
	size_t		nrecs, rem, i;

	if ((fd = open(path, O_RDONLY)) != -1) {

		if (update_lock(raceI, 1, 0) <= 0) {
			d_log("readrace: Lock is suggested removed. Will comply and exit\n");
			close(fd);
			remove_lock(raceI);
			exit(EXIT_FAILURE);
		}

		for (;;) {
			if (read_racedata_chunk(fd, buf, 64, &nrecs, &rem) == -1 || rem != 0) {
				d_log("readrace: Agh! racedata seems to be broken!\n");
				close(fd);
				remove_lock(raceI);
				exit(EXIT_FAILURE);
			}
			if (nrecs == 0)
				break;
			for (i = 0; i < nrecs; i++) {
				switch (buf[i].status) {
					case F_NOTCHECKED:
					case F_CHECKED:
						updatestats(raceI, userI, groupI, buf[i].uname, buf[i].group,
							    buf[i].size, (unsigned long)buf[i].speed, buf[i].start_time);
						break;
					case F_BAD:
						raceI->total.files_bad++;
						raceI->total.bad_size += buf[i].size;
						break;
					case F_NFO:
						raceI->total.nfo_present = 1;
						break;
				}
			}
		}
		close(fd);
	}
}

/*
 * Modified	: 01.18.2002 Author	: Dark0n3
 *
 * Description	: Writes stuff into race file.
 */
void
writerace(const char *path, struct VARS *raceI, unsigned int crc, unsigned char status)
{
	int		fd, found = 0;
	size_t		count = 0, nrecs, rem, i;
	RACEDATA	buf[64], rd;

	d_log("writerace: writing racedata to file %s\n", path);
	/* create file if it doesn't exist */
	if ((fd = open(path, O_CREAT | O_RDWR, 0666)) == -1) {
		if (errno != EEXIST) {
			d_log("writerace: open(%s): %s\n", path, strerror(errno));
			remove_lock(raceI);
			exit(EXIT_FAILURE);
		}
	}

	if (update_lock(raceI, 1, 0) <= 0) {
		d_log("writerace: Lock is suggested removed. Will comply and exit\n");
		close(fd);
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	/* find an existing entry that we will overwrite */
	for (;;) {
		if (read_racedata_chunk(fd, buf, 64, &nrecs, &rem) == -1) {
			d_log("writerace: read(%s): %s\n", path, strerror(errno));
			close(fd);
			remove_lock(raceI);
			exit(EXIT_FAILURE);
		}
		for (i = 0; i < nrecs; i++) {
#if (sfv_cleanup_lowercase)
			if (strncasecmp(buf[i].fname, raceI->file.name, NAME_MAX) == 0) {
#else
			if (strncmp(buf[i].fname, raceI->file.name, NAME_MAX) == 0) {
#endif
				lseek(fd, (off_t)(sizeof(RACEDATA) * count), SEEK_SET);
				found = 1;
				break;
			}
			count++;
		}
		if (found)
			break;
		if (rem != 0) {
			d_log("writerace: short record at %zu, realigning\n", count);
			lseek(fd, (off_t)(sizeof(RACEDATA) * count), SEEK_SET);
			break;
		}
		if (nrecs == 0)
			break;
	}

	bzero(&rd, sizeof(RACEDATA));
	rd.status = status;
	rd.crc32 = crc;

	strlcpy(rd.fname, raceI->file.name, NAMEMAX);
	strlcpy(rd.uname, raceI->user.name, 24);
	strlcpy(rd.group, raceI->user.group, 24);
	rd.size = raceI->file.size;
	rd.speed = raceI->file.speed;
	rd.start_time = raceI->total.start_time;

	if (write(fd, &rd, sizeof(RACEDATA)) != sizeof(RACEDATA))
		d_log("writerace: write failed: %s\n", strerror(errno));

	close(fd);
}

static void
accumulate_racedata(const RACEDATA *r, struct VARS *raceI, struct USERINFO **userI, struct GROUPINFO **groupI)
{
	switch (r->status) {
		case F_NOTCHECKED:
		case F_CHECKED:
			updatestats(raceI, userI, groupI, (char *)r->uname, (char *)r->group,
				    r->size, (unsigned long)r->speed, r->start_time);
			break;
		case F_BAD:
			raceI->total.files_bad++;
			raceI->total.bad_size += r->size;
			break;
		case F_NFO:
			raceI->total.nfo_present = 1;
			break;
	}
}

void
writerace_and_read(const char *path, struct VARS *raceI, struct USERINFO **userI, struct GROUPINFO **groupI, unsigned int crc, unsigned char status)
{
	int		fd, found = 0;
	size_t		count = 0, nrecs, rem, i;
	RACEDATA	buf[64], rd;

	d_log("writerace_and_read: writing and reading racedata %s\n", path);
	if ((fd = open(path, O_CREAT | O_RDWR, 0666)) == -1) {
		if (errno != EEXIST) {
			d_log("writerace_and_read: open(%s): %s\n", path, strerror(errno));
			remove_lock(raceI);
			exit(EXIT_FAILURE);
		}
	}

	if (update_lock(raceI, 1, 0) <= 0) {
		d_log("writerace_and_read: Lock is suggested removed. Will comply and exit\n");
		close(fd);
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	bzero(&rd, sizeof(RACEDATA));
	rd.status = status;
	rd.crc32 = crc;
	strlcpy(rd.fname, raceI->file.name, NAMEMAX);
	strlcpy(rd.uname, raceI->user.name, 24);
	strlcpy(rd.group, raceI->user.group, 24);
	rd.size = raceI->file.size;
	rd.speed = raceI->file.speed;
	rd.start_time = raceI->total.start_time;

	for (;;) {
		if (read_racedata_chunk(fd, buf, 64, &nrecs, &rem) == -1) {
			d_log("writerace_and_read: read(%s): %s\n", path, strerror(errno));
			close(fd);
			remove_lock(raceI);
			exit(EXIT_FAILURE);
		}
		for (i = 0; i < nrecs; i++) {
			if (!found &&
#if (sfv_cleanup_lowercase)
			    strncasecmp(buf[i].fname, raceI->file.name, NAME_MAX) == 0) {
#else
			    strncmp(buf[i].fname, raceI->file.name, NAME_MAX) == 0) {
#endif
				if (pwrite(fd, &rd, sizeof(RACEDATA), (off_t)(sizeof(RACEDATA) * count)) != sizeof(RACEDATA))
					d_log("writerace_and_read: pwrite failed: %s\n", strerror(errno));
				accumulate_racedata(&rd, raceI, userI, groupI);
				found = 1;
			} else {
				accumulate_racedata(&buf[i], raceI, userI, groupI);
			}
			count++;
		}
		if (rem != 0) {
			d_log("writerace_and_read: short record at %zu, realigning\n", count);
			if (!found) {
				if (pwrite(fd, &rd, sizeof(RACEDATA), (off_t)(sizeof(RACEDATA) * count)) != sizeof(RACEDATA))
					d_log("writerace_and_read: pwrite failed: %s\n", strerror(errno));
				accumulate_racedata(&rd, raceI, userI, groupI);
				found = 1;
			}
			break;
		}
		if (nrecs == 0)
			break;
	}

	if (!found) {
		if (pwrite(fd, &rd, sizeof(RACEDATA), (off_t)(sizeof(RACEDATA) * count)) != sizeof(RACEDATA))
			d_log("writerace_and_read: pwrite failed: %s\n", strerror(errno));
		accumulate_racedata(&rd, raceI, userI, groupI);
	}

	close(fd);
}

/* remove file entry from racedata file */
void
remove_from_race(const char *path, const char *f, struct VARS *raceI)
{
	int		fd, dirty = 0;
	size_t		nrecs, rem, i, kept = 0, cap = 0;
	RACEDATA	buf[64], *tmprd = NULL;

	(void)raceI;
	if ((fd = open(path, O_RDONLY)) == -1) {
		d_log("remove_from_race: open(%s): %s\n", path, strerror(errno));
		return;
	}

	for (;;) {
		if (read_racedata_chunk(fd, buf, 64, &nrecs, &rem) == -1) {
			d_log("remove_from_race: read(%s): %s\n", path, strerror(errno));
			close(fd);
			free(tmprd);
			return;
		}
		for (i = 0; i < nrecs; i++) {
			buf[i].fname[NAMEMAX - 1] = '\0';
#if (sfv_cleanup_lowercase)
			if (strcasecmp(buf[i].fname, f) == 0) {
#else
			if (strcmp(buf[i].fname, f) == 0) {
#endif
				dirty = 1;
				continue;
			}
			if (append_racedata(&tmprd, &kept, &cap, &buf[i]) != 0) {
				d_log("remove_from_race: out of memory\n");
				close(fd);
				free(tmprd);
				return;
			}
		}
		if (rem != 0) {
			dirty = 1;
			break;
		}
		if (nrecs == 0)
			break;
	}

	close(fd);

	if (dirty && rewrite_racedata(path, tmprd, kept) != 0)
		d_log("remove_from_race: rewrite(%s): %s\n", path, strerror(errno));

	free(tmprd);
}

static int
load_racedata_prefix(int fd, size_t count, RACEDATA **out, size_t *out_len, size_t *out_cap)
{
	size_t	bytes, got = 0;
	char	*p;

	if (count == 0)
		return 0;
	if (count > SIZE_MAX / sizeof(RACEDATA))
		return -1;
	bytes = count * sizeof(RACEDATA);
	*out = malloc(bytes);
	if (!*out)
		return -1;
	*out_cap = count;
	p = (char *)*out;
	while (got < bytes) {
		ssize_t r = pread(fd, p + got, bytes - got, (off_t)got);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			free(*out);
			*out = NULL;
			*out_cap = 0;
			return -1;
		}
		if (r == 0)
			break;
		got += (size_t)r;
	}
	*out_len = got / sizeof(RACEDATA);
	for (got = 0; got < *out_len; got++)
		(*out)[got].fname[NAMEMAX - 1] = '\0';
	return 0;
}

int
verify_racedata(const char *path, struct VARS *raceI)
{
	int		fd, dirty = 0;
	size_t		nrecs, rem, i, kept = 0, cap = 0, clean_prefix = 0;
	RACEDATA	buf[64], *tmprd = NULL;

	(void)raceI;
	if ((fd = open(path, O_RDONLY)) == -1) {
		d_log("verify_racedata: open(%s): %s\n", path, strerror(errno));
		return 0;
	}

	for (;;) {
		if (read_racedata_chunk(fd, buf, 64, &nrecs, &rem) == -1) {
			d_log("verify_racedata: read(%s): %s\n", path, strerror(errno));
			close(fd);
			free(tmprd);
			return 0;
		}
		for (i = 0; i < nrecs; i++) {
			buf[i].fname[NAMEMAX - 1] = '\0';
			d_log("  verify_racedata: Verifying %s..\n", buf[i].fname);
			if (!buf[i].fname[0]) {
				d_log("  verify_racedata: ERROR! Something is wrong with the racedata!\n");
				if (!dirty) {
					if (load_racedata_prefix(fd, clean_prefix, &tmprd, &kept, &cap) != 0) {
						d_log("verify_racedata: out of memory\n");
						close(fd);
						return 0;
					}
					dirty = 1;
				}
			} else if (fileexists(buf[i].fname)) {
				if (!dirty) {
					clean_prefix++;
				} else if (append_racedata(&tmprd, &kept, &cap, &buf[i]) != 0) {
					d_log("verify_racedata: out of memory\n");
					close(fd);
					free(tmprd);
					return 0;
				}
			} else {
				d_log("verify_racedata: Oops! %s is missing - removing from racedata\n", buf[i].fname);
				create_missing(buf[i].fname);
				if (!dirty) {
					if (load_racedata_prefix(fd, clean_prefix, &tmprd, &kept, &cap) != 0) {
						d_log("verify_racedata: out of memory\n");
						close(fd);
						return 0;
					}
					dirty = 1;
				}
			}
		}
		if (rem != 0) {
			d_log("verify_racedata: dropping short trailing record (%zu of %zu bytes)\n", rem, sizeof(RACEDATA));
			if (!dirty) {
				if (load_racedata_prefix(fd, clean_prefix, &tmprd, &kept, &cap) != 0) {
					d_log("verify_racedata: out of memory\n");
					close(fd);
					return 0;
				}
				dirty = 1;
			}
			break;
		}
		if (nrecs == 0)
			break;
	}

	close(fd);

	if (dirty) {
		d_log("  verify_racedata: rewrite(%s, %zu records)\n", path, kept);
		if (rewrite_racedata(path, tmprd, kept) != 0) {
			d_log("verify_racedata: rewrite(%s): %s\n", path, strerror(errno));
			free(tmprd);
			return 0;
		}
	}

	free(tmprd);
	return 1;
}

static int
lock_headdata(int fd)
{
	struct flock fl;

	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_start = 0;
	fl.l_len = 0;
	while (fcntl(fd, F_SETLKW, &fl) == -1) {
		if (errno != EINTR)
			return -1;
	}
	return 0;
}

#if (lock_optimize > 0)
static unsigned long long lock_last_check_ms = 0;
static pid_t lock_last_pid = 0;
static char lock_last_path[PATH_MAX];
static unsigned int lock_last_data_type = 0;
static unsigned int lock_last_data_completed = 0;

static unsigned long long
monotonic_ms(void)
{
#ifdef CLOCK_MONOTONIC
	struct timespec ts;

	if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
		return (unsigned long long)ts.tv_sec * 1000ULL + (unsigned long long)(ts.tv_nsec / 1000000L);
#endif
	{
		struct timeval tv;

		gettimeofday(&tv, NULL);
		return (unsigned long long)tv.tv_sec * 1000ULL + (unsigned long long)(tv.tv_usec / 1000L);
	}
}

static void
reset_lock_throttle(void)
{
	lock_last_check_ms = 0;
	lock_last_pid = 0;
	lock_last_path[0] = '\0';
	lock_last_data_type = 0;
	lock_last_data_completed = 0;
}
#else
#define reset_lock_throttle() ((void)0)
#endif


/**
 * create_lock - set a lock and update the header file
 * @raceI: active VARS data
 * @path: path of the release being scanned
 * @progtype: a code for what program calls the lock is found in constants.h
 * @force_lock: used to suggest/force a lock on the file
 *              0 = default, no special treatment
 *              1 = suggest a lock
 *              2 = force a lock
 *              3 = acquire or report active holder (legacy queue argument ignored)
 * 
 *
 * Return: progtype for active lock, 1 for version mismatch, 0 for success, -1 for failure
 */
int
create_lock(struct VARS *raceI, const char *path, unsigned int progtype, unsigned int force_lock, unsigned int queue)
{
	int			fd;
	HEADDATA	hd;
	struct stat	head_stat;
	unsigned int current_pid = (unsigned int)getpid();

	(void)queue;
	reset_lock_throttle();

	/* this should really be moved out of the proc - we'll worry about it later */
	safe_snprintf(raceI->headpath, PATH_MAX, "%s/%s/headdata", storage, path);

	if ((fd = open(raceI->headpath, O_CREAT | O_RDWR, 0666)) == -1) {
		d_log_ext("create_lock", "open(%s): %s\n", raceI->headpath, strerror(errno));
		exit(EXIT_FAILURE);
	}

	if (lock_headdata(fd) == -1) {
		d_log_ext("create_lock", "fcntl lock failed: %s\n", strerror(errno));
		close(fd);
		return -1;
	}

	memset(&hd, 0, sizeof(hd));
	if (fstat(fd, &head_stat) == -1) {
		d_log_ext("create_lock", "fstat() failed: %s\n", strerror(errno));
		close(fd);
		return -1;
	}

	if (head_stat.st_size < (off_t)sizeof(HEADDATA)) {
		d_log_ext("create_lock", "no previous head file found, initializing new head file.\n");
		hd.data_version = sfv_version;
		raceI->data_type = hd.data_type = 0;
		hd.data_in_use = progtype;
		raceI->data_incrementor = hd.data_incrementor = 1;
		raceI->data_queue = hd.data_queue = 0;
		hd.data_qcurrent = 0;
		raceI->misc.data_completed = hd.data_completed = 0;
		hd.data_pid = current_pid;
		lseek(fd, 0L, SEEK_SET);
		if (write(fd, &hd, sizeof(HEADDATA)) != sizeof(HEADDATA)) {
			d_log_ext("create_lock", "write failed: %s\n", strerror(errno));
			raceI->data_in_use = 0;
			close(fd);
			return -1;
		}
		raceI->data_in_use = progtype;
		d_log_ext("create_lock", "lock set successfully.\n");

		close(fd);
		return 0;
	}

	if (read(fd, &hd, sizeof(HEADDATA)) != sizeof(HEADDATA)) {
		d_log_ext("create_lock", "read() failed: %s\n", strerror(errno));
		close(fd);
		return -1;
	}

	if (hd.data_version != sfv_version) {
		d_log_ext("create_lock", "version of datafile mismatch. Stopping and suggesting a cleanup.\n");
		close(fd);
		return 1;
	}
	
	raceI->data_type = raceI->misc.release_type = hd.data_type;
	raceI->misc.data_completed = hd.data_completed;

	if (hd.data_in_use && (!hd.data_pid || !is_process_running(hd.data_pid))) {
		if (hd.data_pid) {
			d_log_ext("create_lock", "re-using head file, previously set pid %d is not running anymore, unlocking.\n", hd.data_pid);
		} else {
			d_log_ext("create_lock", "re-using head file.\n");
		}
		hd.data_in_use = 0;
		hd.data_pid = 0;
	}

	if (force_lock == 2 && hd.data_in_use == PROGTYPE_RESCAN) {
		d_log_ext("create_lock", "unlock forced.\n");
	} else if (hd.data_in_use) {
		d_log_ext("create_lock", "lock is currently active by %d.\n", hd.data_pid);
		raceI->data_incrementor = hd.data_incrementor;
		raceI->data_queue = 0;
		raceI->data_in_use = 0;
		close(fd);
		return hd.data_in_use;
	}

	if (force_lock == 1) {				/* lock suggested - reseting the incrementor to 0 */
		d_log_ext("create_lock", "unlock suggested.\n");
		hd.data_incrementor = 0;
	} else {					/* lock is free or unlock is forced. */
		hd.data_incrementor = 1;
		hd.data_in_use = progtype;
	}

	raceI->data_incrementor = hd.data_incrementor;
	raceI->data_queue = hd.data_queue = 0;
	hd.data_qcurrent = 0;
	hd.data_pid = current_pid;

	lseek(fd, 0L, SEEK_SET);
	if (write(fd, &hd, sizeof(HEADDATA)) != sizeof(HEADDATA)) {
		d_log_ext("create_lock", "write failed: %s\n", strerror(errno));
		raceI->data_in_use = 0;
		close(fd);
		return -1;
	}
	raceI->data_in_use = progtype;

	d_log_ext("create_lock", "lock set successfully.\n");
	close(fd);
	return 0;
}

/* Remove the lock
 */
void
remove_lock(struct VARS *raceI)
{
	int			fd;
	HEADDATA	hd;

	if (!raceI->headpath[0] || !raceI->data_in_use) {
		d_log_ext("remove_lock", "lock not removed - no lock was set\n");
		return;
	}
	reset_lock_throttle();

	if ((fd = open(raceI->headpath, O_RDWR, 0666)) == -1) {
		d_log_ext("remove_lock", "open(%s): %s\n", raceI->headpath, strerror(errno));
		raceI->data_in_use = 0;
		return;
	}

	if (lock_headdata(fd) == -1) {
		d_log_ext("remove_lock", "fcntl lock failed: %s\n", strerror(errno));
		close(fd);
		raceI->data_in_use = 0;
		return;
	}

	memset(&hd, 0, sizeof(hd));
	if (read(fd, &hd, sizeof(HEADDATA)) != sizeof(HEADDATA)) {
		d_log_ext("remove_lock", "read() failed: %s\n", strerror(errno));
		close(fd);
		raceI->data_in_use = 0;
		return;
	}

	if (!hd.data_in_use || hd.data_pid != (unsigned int)getpid()) {
		d_log_ext("remove_lock", "not removing lock (in_use=%u, owner pid=%u)\n", hd.data_in_use, hd.data_pid);
		close(fd);
		raceI->data_in_use = 0;
		return;
	}

	hd.data_in_use = 0;
	hd.data_pid = 0;
	hd.data_completed = raceI->misc.data_completed;
	hd.data_incrementor = 0;
	hd.data_queue = 0;
	hd.data_qcurrent = 0;

	lseek(fd, 0L, SEEK_SET);
	if (write(fd, &hd, sizeof(HEADDATA)) != sizeof(HEADDATA)) {
		d_log_ext("remove_lock", "write failed: %s\n", strerror(errno));
	}
	close(fd);
	raceI->data_in_use = 0;

	d_log_ext("remove_lock", "lock removed.\n");
}

/* update a lock. This should be used after each file checked.
 * This procs task is mainly to 'touch' the lock and to check that nothing else wants the lock.
 * Please note:
 *   if counter == 0 a suggested lock-removal will be written. if >0 it's used as normal.
 *   if datatype != 0, this datatype will be written.
 *
 *  return: >0 ok, 0 lock remove suggested, -1 lock owned by another process
 */

int
update_lock(struct VARS *raceI, unsigned int counter, unsigned int datatype)
{
	int			fd;
	HEADDATA	hd;
	struct stat	head_stat;

	if (!raceI->headpath[0]) {
		d_log_ext("update_lock", "variable 'headpath' empty - assuming no lock is set\n");
		return 1;
	}

	if (!raceI->data_in_use && counter) {
		d_log_ext("update_lock", "not updating lock - no lock set\n");
		return 1;
	}

#if (lock_optimize > 0)
	if (counter && !datatype && raceI->data_incrementor > 1 &&
	    lock_last_check_ms != 0 && lock_last_pid == getpid() &&
	    !strcmp(lock_last_path, raceI->headpath)) {
		unsigned long long now_ms = monotonic_ms();

		if (now_ms >= lock_last_check_ms && now_ms - lock_last_check_ms < 100ULL) {
			raceI->data_type = raceI->misc.release_type = lock_last_data_type;
			raceI->misc.data_completed = lock_last_data_completed;
			return (int)raceI->data_incrementor;
		}
	}
#endif

	if ((fd = open(raceI->headpath, O_RDWR, 0666)) == -1) {
		d_log_ext("update_lock", "open(%s): %s\n", raceI->headpath, strerror(errno));
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	if (lock_headdata(fd) == -1) {
		d_log_ext("update_lock", "fcntl lock failed: %s\n", strerror(errno));
		close(fd);
		reset_lock_throttle();
		return -1;
	}

	if (read(fd, &hd, sizeof(HEADDATA)) != sizeof(HEADDATA)) {
		d_log_ext("update_lock", "read() failed: %s\n", strerror(errno));
		close(fd);
		remove_lock(raceI);
		return 1;
	}

	if (hd.data_version != sfv_version) {
		d_log_ext("update_lock", "version of datafile mismatch. Stopping and suggesting a cleanup.\n");
		close(fd);
		remove_lock(raceI);
		return 1;
	}

	if ((hd.data_in_use != raceI->data_in_use) && counter) {
		d_log_ext("update_lock", "Lock not active or progtype mismatch - no choice but to exit.\n");
		close(fd);
		remove_lock(raceI);
		exit(EXIT_FAILURE);
	}

	raceI->data_type = raceI->misc.release_type = hd.data_type;
	raceI->misc.data_completed = hd.data_completed;

	unsigned int current_pid = (unsigned int) getpid();
	if (hd.data_pid != current_pid && counter) {
		d_log_ext("update_lock", "Oops! Race condition - another process has the lock. pid: %d != %d\n", hd.data_pid, current_pid);
		close(fd);
		reset_lock_throttle();
		return -1;
	}

	if (!counter && hd.data_in_use != PROGTYPE_RESCAN) {
		close(fd);
		return 0;
	}

	if (!hd.data_incrementor) {
		d_log_ext("update_lock", "Lock suggested removed by a different process (%d/%d).\n", hd.data_incrementor, raceI->data_incrementor);
	} else if (counter) {
		hd.data_incrementor++;
	} else {
		hd.data_incrementor = 0;
	}

	if (datatype && counter) {
		hd.data_type = datatype;
		raceI->data_type = raceI->misc.release_type = hd.data_type;
	}

	{
		int do_write = (hd.data_incrementor && !lock_optimize) || datatype || !hd.data_incrementor;

		if (!do_write && hd.data_incrementor > 1 && fstat(fd, &head_stat) == 0 &&
		    time(NULL) - head_stat.st_ctime >= lock_optimize) {
			do_write = 1;
		}
		if (do_write) {
			lseek(fd, 0L, SEEK_SET);
			if (write(fd, &hd, sizeof(HEADDATA)) != sizeof(HEADDATA)) {
				d_log_ext("update_lock", "write failed: %s\n", strerror(errno));
			}
			d_log_ext("update_lock", "updating lock (incrementor=%d)\n", raceI->data_incrementor);
		}
	}
	close(fd);
	if (counter) {
		raceI->data_incrementor = hd.data_incrementor;
		raceI->data_in_use = hd.data_in_use;
#if (lock_optimize > 0)
		if (hd.data_incrementor > 1) {
			lock_last_check_ms = monotonic_ms();
			lock_last_pid = (pid_t)current_pid;
			strlcpy(lock_last_path, raceI->headpath, sizeof(lock_last_path));
			lock_last_data_type = hd.data_type;
			lock_last_data_completed = hd.data_completed;
		} else {
			reset_lock_throttle();
		}
#endif
	}
	return hd.data_incrementor;
}

short int
match_file(char *rname, char *f)
{
	int		n;
	FILE	*file = NULL;
	RACEDATA	rd;

	n = 0;
	if (!(file = fopen(rname, "r+"))) {
		d_log("match_file: Error fopen(%s): %s\n", rname, strerror(errno));
		return n;
	}
		
	while (fread(&rd, sizeof(RACEDATA), 1, file)) {
		if (strncmp(rd.fname, f, NAME_MAX) == 0	&& rd.status == F_CHECKED) {
			d_log("match_file: '%s' == '%s'\n", rd.fname, f);
			n = 1;
			break;
		}
	}
	fclose(file);
	
	return n;
}

static int
read_exact(int fd, uint8_t *buf, size_t len)
{
	size_t off = 0;

	while (off < len) {
		ssize_t n = read(fd, buf + off, len - off);

		if (n < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (n == 0)
			return 0;
		off += (size_t)n;
	}
	return 1;
}

static uint16_t
read_le16(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t
read_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int
read_vint_fd(int fd, uint64_t *out, size_t *consumed)
{
	uint64_t val = 0;
	unsigned int shift = 0;
	size_t count = 0;

	while (count < 10) {
		uint8_t b = 0;

		if (read_exact(fd, &b, 1) != 1)
			return 0;
		count++;
		if (count == 10 && (b & 0xFE))
			return 0;
		val |= (uint64_t)(b & 0x7F) << shift;
		if (!(b & 0x80)) {
			*out = val;
			if (consumed)
				*consumed = count;
			return 1;
		}
		shift += 7;
	}
	return 0;
}

static int
check_rar4(int fd, uint64_t fsize)
{
	uint64_t off = 7;
	int blocks;

	for (blocks = 0; blocks < 1024 && off + 7 <= fsize; blocks++) {
		uint8_t hdr[7];
		uint8_t head_type;
		uint16_t head_flags, head_size;
		uint64_t add_size = 0;

		if (lseek(fd, (off_t)off, SEEK_SET) == (off_t)-1)
			return 0;
		if (read_exact(fd, hdr, sizeof(hdr)) != 1)
			return 0;
		head_type = hdr[2];
		head_flags = read_le16(hdr + 3);
		head_size = read_le16(hdr + 5);
		if (head_size < 7 || head_size > fsize - off)
			return 0;

		if (head_type == 0x73 && (head_flags & 0x0080))
			return 1;	/* MHD_PASSWORD: encrypted archive headers */
		if (head_type == 0x74 && (head_flags & 0x0004))
			return 1;	/* LHD_PASSWORD: encrypted file */
		if (head_type == 0x7B)
			return 0;	/* ENDARC_HEAD */

		if ((head_flags & 0x8000) || head_type == 0x74) {
			uint8_t addbuf[4];

			if (head_size < 11)
				return 0;
			if (read_exact(fd, addbuf, sizeof(addbuf)) != 1)
				return 0;
			add_size = read_le32(addbuf);
			if (head_type == 0x74 && (head_flags & 0x0100)) {
				uint8_t hibuf[4];

				if (head_size < 36)
					return 0;
				if (lseek(fd, (off_t)(off + 32), SEEK_SET) == (off_t)-1)
					return 0;
				if (read_exact(fd, hibuf, sizeof(hibuf)) != 1)
					return 0;
				add_size |= (uint64_t)read_le32(hibuf) << 32;
			}
		}

		if (add_size > fsize - off - head_size)
			return 0;
		off += (uint64_t)head_size + add_size;
	}
	return 0;
}

static int
check_rar5(int fd, uint64_t fsize)
{
	uint64_t off = 8;
	int blocks;

	for (blocks = 0; blocks < 1024 && off + 6 <= fsize; blocks++) {
		uint8_t crcbuf[4];
		uint64_t header_size = 0, head_type = 0, head_flags = 0;
		uint64_t extra_size = 0, data_size = 0;
		uint64_t body_start, body_end, cur;
		size_t sz_len = 0, n1 = 0, n2 = 0, ne = 0, nd = 0;

		if (lseek(fd, (off_t)off, SEEK_SET) == (off_t)-1)
			return 0;
		if (read_exact(fd, crcbuf, sizeof(crcbuf)) != 1)
			return 0;
		if (!read_vint_fd(fd, &header_size, &sz_len))
			return 0;
		if (header_size == 0 || header_size > 2U * 1024U * 1024U)
			return 0;

		body_start = off + 4 + sz_len;
		if (body_start > fsize || header_size > fsize - body_start)
			return 0;
		body_end = body_start + header_size;

		if (!read_vint_fd(fd, &head_type, &n1))
			return 0;
		if (head_type == 4)
			return 1;	/* HEAD_CRYPT: encrypted archive headers */
		if (head_type == 5)
			return 0;	/* HEAD_ENDARC */

		if (!read_vint_fd(fd, &head_flags, &n2))
			return 0;
		cur = body_start + n1 + n2;
		if (head_flags & 0x0001) {
			if (!read_vint_fd(fd, &extra_size, &ne))
				return 0;
			cur += ne;
		}
		if (head_flags & 0x0002) {
			if (!read_vint_fd(fd, &data_size, &nd))
				return 0;
			cur += nd;
		}
		if (cur > body_end)
			return 0;

		if (head_type == 2 && (head_flags & 0x0001) && extra_size > 0) {
			uint64_t epos;

			if (extra_size > body_end - cur)
				return 0;
			epos = body_end - extra_size;
			while (epos < body_end) {
				uint64_t rec_size = 0, rec_type = 0, rec_start;
				size_t rsz_len = 0, rt_len = 0;

				if (lseek(fd, (off_t)epos, SEEK_SET) == (off_t)-1)
					return 0;
				if (!read_vint_fd(fd, &rec_size, &rsz_len) || rec_size == 0)
					break;
				rec_start = epos + rsz_len;
				if (rec_start > body_end || rec_size > body_end - rec_start)
					break;
				if (!read_vint_fd(fd, &rec_type, &rt_len) || rt_len > rec_size)
					break;
				if (rec_type == 0x01)
					return 1;	/* FHEXTRA_CRYPT: encrypted file */
				epos = rec_start + rec_size;
			}
		}

		if (data_size > fsize - body_end)
			return 0;
		off = body_end + data_size;
	}
	return 0;
}

/*
 * check_rarfile - check for password protected rarfiles (RAR4 and RAR5)
 */
int
check_rarfile(const char *filename)
{
	static const uint8_t rar4_sig[7] = { 0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x00 };
	static const uint8_t rar5_sig[8] = { 0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x01, 0x00 };
	int fd, pw = 0;
	struct stat st;
	uint8_t sig[8];

	if ((fd = open(filename, O_RDONLY)) == -1) {
		d_log("check_rarfile: Failed to open file (%s): %s\n", filename, strerror(errno));
		return 0;
	}
	if (fstat(fd, &st) == -1 || !S_ISREG(st.st_mode) || st.st_size < 7) {
		close(fd);
		return 0;
	}
	if (read_exact(fd, sig, 7) != 1) {
		close(fd);
		return 0;
	}
	if (!memcmp(sig, rar4_sig, sizeof(rar4_sig))) {
		pw = check_rar4(fd, (uint64_t)st.st_size);
	} else if (st.st_size >= 8 && !memcmp(sig, rar5_sig, 7) &&
	           read_exact(fd, sig + 7, 1) == 1 && sig[7] == rar5_sig[7]) {
		pw = check_rar5(fd, (uint64_t)st.st_size);
	} else {
		close(fd);
		return 0;	/* Not a rar file */
	}

	d_log("check_rarfile: %s %s pw protection\n", filename, pw ? "has" : "does not have");
	close(fd);
	return pw;
}


int
extract_diz(const char *zipfile)
{
	char		uzfn[NAME_MAX + 3];
	char		*unzip_diz_args[] = { unzip_bin, "-qqjnCLL", uzfn, "file_id.diz", NULL };
	struct stat	st;
	int		rc;

	snprintf(uzfn, sizeof(uzfn), "./%s", zipfile);
	rc = execute_argv(unzip_diz_args);
	if (lstat("file_id.diz", &st) == 0 && !S_ISREG(st.st_mode)) {
		d_log("extract_diz: refusing non-regular file_id.diz extracted from %s\n", zipfile);
		unlink("file_id.diz");
		return -1;
	}
	return rc;
}

/*
 * check_zipfile - check rarfile for pw protection and strips zip for banned files, and extracts .nfo
 * psxc r2126 (v1)
 */
int
check_zipfile(const char *dirname, const char *zipfile, int do_nfo)
{
	int             ret = 0;
	char            path_buf[PATH_MAX];
	struct stat     linfo;
	int             is_reg;
#if (extract_nfo)
	char            nfo_buf[NAME_MAX];
	int             have_nfo = 0;
	time_t          t = 0;
	char           *ext;
#endif
#if (zip_clean)
	char		**banned_names = NULL;
	size_t		 banned_len = 0, banned_cap = 0, bi;
#endif
	DIR            *dir;
	struct dirent  *dp;

	if (!(dir = opendir(dirname)))
		return 0;
	while ((dp = readdir(dir))) {
		if (!strcmp(dp->d_name, ".") || !strcmp(dp->d_name, ".."))
			continue;
		safe_snprintf(path_buf, sizeof(path_buf), "%s/%s", dirname, dp->d_name);
		is_reg = (lstat(path_buf, &linfo) == 0 && S_ISREG(linfo.st_mode));
#if (test_for_password)
		if (!ret && is_reg)
			ret = check_rarfile(path_buf);
#endif
		if (!strcasecmp("file_id.diz", dp->d_name)) {  	// make lowercase
			if (!is_reg) {
				d_log("check_zipfile: skipping non-regular %s\n", dp->d_name);
				continue;
			}
			if (rename(path_buf, "file_id.diz") == 0) {
				if (chmod("file_id.diz", 0644))
					d_log("check_zipfile: Failed to chmod %s: %s\n", "file_id.diz", strerror(errno));
			} else
				d_log("check_zipfile: Failed to move %s: %s\n", path_buf, strerror(errno));
			continue;
		}
#if (zip_clean)
		if (filebanned_match(dp->d_name)) {
			char *copy;
			d_log("check_zipfile: banned file detected: %s\n", dp->d_name);
			if (banned_len == banned_cap) {
				size_t ncap = banned_cap ? banned_cap * 2 : 16;
				char **nb = realloc(banned_names, ncap * sizeof(*nb));
				if (nb) {
					banned_names = nb;
					banned_cap = ncap;
				}
			}
			if (banned_len < banned_cap && (copy = strdup(dp->d_name)))
				banned_names[banned_len++] = copy;
			continue;
		}
#endif
#if (extract_nfo)
		if (!is_reg)
			continue;
		ext = find_last_of(dp->d_name, ".");
		if (*ext == '.')
			ext++;
		if (strcomp("nfo", ext)) {
			if (!have_nfo || linfo.st_ctime < t) {
				strlcpy(nfo_buf, dp->d_name, NAME_MAX);
				t = linfo.st_ctime;
				have_nfo = 1;
				continue;
			}
		}
#endif
	}
#if (zip_clean)
	if (banned_len > 0) {
		if (!fileexists(zip_bin)) {
			d_log("check_zipfile: ERROR! Not able to remove banned file from zip - zip_bin (%s) does not exist!\n", zip_bin);
		} else {
			char zfn[NAME_MAX + 3];
			char *zip_args[4 + 64 + 1];

			/* "./" keeps a name such as -foo.zip from being read as options */
			snprintf(zfn, sizeof(zfn), "./%s", zipfile);
			for (bi = 0; bi < banned_len; ) {
				size_t chunk = banned_len - bi;
				size_t j;
				if (chunk > 64)
					chunk = 64;
				zip_args[0] = zip_bin;
				zip_args[1] = "-qqd";
				zip_args[2] = zfn;
				zip_args[3] = "--";
				for (j = 0; j < chunk; j++)
					zip_args[4 + j] = banned_names[bi + j];
				zip_args[4 + chunk] = NULL;
				if (execute_argv(zip_args))
					d_log("check_zipfile: Failed to remove banned file(s) from zip.\n");
				bi += chunk;
			}
		}
		for (bi = 0; bi < banned_len; bi++)
			free(banned_names[bi]);
		free(banned_names);
	}
#endif
#if (extract_nfo)
	if (have_nfo) {
		if (!do_nfo) {
			safe_snprintf(path_buf, sizeof(path_buf), "%s/%s", dirname, nfo_buf);
			strtolower(nfo_buf);
			if (rename(path_buf, nfo_buf) == 0) {
				if (chmod(nfo_buf, 0644))
					d_log("check_zipfile: Failed to chmod %s: %s\n", nfo_buf, strerror(errno));
				d_log("check_zipfile: nfo extracted - %s\n", nfo_buf);
			} else
				d_log("check_zipfile: Failed to move %s: %s\n", path_buf, strerror(errno));
		} else
			d_log("check_zipfile: nfo NOT extracted - a nfo already exist in dir\n");
	}
#endif
	rewinddir(dir);
	while ((dp = readdir(dir))) {
		if (!strcmp(dp->d_name, ".") || !strcmp(dp->d_name, ".."))
			continue;
		safe_snprintf(path_buf, sizeof(path_buf), "%s/%s", dirname, dp->d_name);
		unlink(path_buf);
	}
	closedir(dir);
	rmdir(dirname);
	return ret;
}

void removedir(const char *dirname)
{
	DIR            *dir;
	struct dirent  *dp;
	char            path_buf[PATH_MAX];

	if (!(dir = opendir(dirname)))
		return;
	rewinddir(dir);
	while ((dp = readdir(dir))) {
		if (!strcmp(dp->d_name, ".") || !strcmp(dp->d_name, ".."))
			continue;
		safe_snprintf(path_buf, sizeof(path_buf), "%s/%s", dirname, dp->d_name);
		unlink(path_buf);
	}
	closedir(dir);
	rmdir(dirname);
	return;
}

/* create a comma separated list of dirnames - used for affils
 * needs a bit of work yet...
 */
void create_dirlist(const char *dirnames, char *affillist, const int limit)
{
	DIR            *dir;
	struct dirent  *dp;
	char		*p = 0, *s = 0, *t = 0;
	int		n = 0, m = 0, q = strlen(dirnames);
	char		*dlist = NULL;

	dlist = ng_realloc2(dlist, q+4, 1, 1, 1);
//	dlist = malloc(q+4);
//	bzero(dlist, q+4);
	s = dlist;
	t = dlist;

	memcpy(dlist, dirnames, q);
	while (m <= q) {
		if (*s == '\0' || *s == ' ') {
			*s = '\0';
			if (!strlen(t) || !(dir = opendir(t))) {
				ng_free(dlist);
				return;
			}
			rewinddir(dir);
			while ((dp = readdir(dir))) {
				if (!strncmp(dp->d_name, ".", 1))
					continue;
				n = strlen(affillist);
				if ((unsigned)(n + strlen(dp->d_name) + 1) < (unsigned)limit) {
					p = affillist + n;
					if (n) {
						*p = ',';
						p++;
					}
					memcpy(p, dp->d_name, strlen(dp->d_name));
				} else {
					d_log("create_dirlist: Too many dirs - unable to add more.\n");
					d_log("create_dirlist: List so far = '%s'\n", affillist);
					closedir(dir);
					ng_free(dlist);
					return;
				}
			}
			closedir(dir);
			affillist[limit - 1] = '\0';
			d_log("create_dirlist: List so far = '%s'\n", affillist);
			s++;
			t = s;
		}
		s++;
		m++;
	}
	ng_free(dlist);
	return;
}

/*
 * lenient_compare - compare two filenames - ignore case and mix certain chars depending on config.
 * psxc r2173 (v1)
 */
int
lenient_compare(char *name1, char *name2)
{
	int x = strlen(name1);
	char a[2];
	char b[2];

	a[1] = b[1] = '\0';

	if (strlen(name1) != strlen(name2))
		return 0;

	while (x) {
		a[0] = name1[x - 1];
		b[0] = name2[x - 1];
		if (a[0] != b[0]) {
#if (sfv_cleanup_lowercase)
			strtolower(a);
			strtolower(b);
#endif
#if (sfv_lenient)
			if (a[0] == ' ' || a[0] == ',' || a[0] == '.' || a[0] == '-' || a[0] == '_')
				a[0] = '*';
			if (b[0] == ' ' || b[0] == ',' || b[0] == '.' || b[0] == '-' || b[0] == '_')
				b[0] = '*';
#endif
			if (a[0] != b[0])
				return 0;
		}
		x--;
	}
	return 1;
}

/*
 * Read the data-type from headdata
 * mod by |DureX|, edited by psxc
 */
int
read_headdata(const char *headpath)
{
	int fd = 0;
	HEADDATA hd;

	if ((fd = open(headpath, O_RDONLY)) == -1) {
		d_log("read_headdata: failed to open(%s): %s - returning '0' as data_type\n", headpath, strerror(errno));
		return 0;
	}
	if ((read(fd, &hd, sizeof(HEADDATA))) != sizeof(HEADDATA)) {
		d_log("read_headdata: failed to read %s : %s - returning '0' as data_type\n", headpath, strerror(errno));
		close(fd);
		return 0;
	}
	close(fd);

	return hd.data_type;
}

/*
 * First version: 2013.07.21 by Sked
 * Description	: Parses an sfv, testing any present files and
 * removing no-sfv links and -missing files
 * Returns 0 if everything went fine, 2 if there were problems with the SFV
 */
int
parse_sfv(char *sfvfile, GLOBAL *g, DIR *dir) {
	int cnt, cnt2;
	char *ext = 0;
	struct dirent *dp;

	d_log("parse_sfv: Parsing sfv and creating sfv data from %s\n", sfvfile);
	if (copysfv(sfvfile, g->l.sfv, &g->v)) {
		d_log("parse_sfv: Found invalid entries in SFV.\n");
		mark_as_bad(sfvfile);
		unlink(g->l.race);
		unlink(g->l.sfv);

		rewinddir(dir);
		while ((dp = readdir(dir))) {
			cnt = cnt2 = (int)strlen(dp->d_name);
			ext = dp->d_name;
			while (ext[cnt] != '-' && cnt > 0)
				cnt--;
			if (ext[cnt] != '-')
				cnt = cnt2;
			else
				cnt++;
			ext += cnt;
			if (!strncmp(ext, "missing", 7))
				unlink(dp->d_name);
		}
		return 2;
	}

#if ( create_missing_sfv_link == TRUE )
	if (g->l.sfv_incomplete) {
		d_log("parse_sfv: Removing missing-sfv indicator (if any)\n");
		unlink(g->l.sfv_incomplete);
	}
#endif

#if (use_partial_on_noforce == TRUE)
	if ( (force_sfv_first == FALSE) || matchpartialpath(noforce_sfv_first_dirs, g->l.path))
#else
	if ( (force_sfv_first == FALSE) || matchpath(noforce_sfv_first_dirs, g->l.path))
#endif
	{
		if (fileexists(g->l.race) && fileexists(g->l.sfv)) {
			d_log("parse_sfv: Testing files marked as untested\n");
			testfiles(&g->l, &g->v, 0);
		}
	}
	d_log("parse_sfv: Reading file count from SFV\n");
	readsfv(g->l.sfv, &g->v, 0);

	if (g->v.total.files == 0) {
		d_log("parse_sfv: SFV seems to have no files of accepted types, or has errors.\n");
		unlink(g->l.sfv);
		mark_as_bad(sfvfile);
		return 2;
	}

	if (fileexists(g->l.race)) {
		d_log("parse_sfv: Reading race data from file to memory\n");
		readrace(g->l.race, &g->v, g->ui, g->gi);
	}
	d_log("parse_sfv: Making sure that release is not marked as complete\n");
	removecomplete(g->v.misc.release_type);

	if (deny_resume_sfv == TRUE) {
		if (copyfile(sfvfile, g->l.sfvbackup))
			d_log("parse_sfv: failed to make backup of sfv (%s)\n", sfvfile);
		else
			d_log("parse_sfv: created backup of sfv (%s)\n", sfvfile);
	}

	return 0;
}

/* Single-pass removal of a file entry from racedata (returns 1 if removed, 0 otherwise) */
int
race_delete_entry(const char *path, const char *f)
{
	int		fd, dirty = 0, removed = 0;
	size_t		nrecs, rem, i, kept = 0, cap = 0;
	RACEDATA	buf[64], *tmprd = NULL;

	if ((fd = open(path, O_RDONLY)) == -1) {
		d_log("race_delete_entry: open(%s): %s\n", path, strerror(errno));
		return 0;
	}

	for (;;) {
		if (read_racedata_chunk(fd, buf, 64, &nrecs, &rem) == -1) {
			d_log("race_delete_entry: read(%s): %s\n", path, strerror(errno));
			close(fd);
			free(tmprd);
			return 0;
		}
		for (i = 0; i < nrecs; i++) {
			buf[i].fname[NAMEMAX - 1] = '\0';
#if (sfv_cleanup_lowercase)
			if (strcasecmp(buf[i].fname, f) == 0) {
#else
			if (strcmp(buf[i].fname, f) == 0) {
#endif
				dirty = 1;
				removed = 1;
				continue;
			}
			if (append_racedata(&tmprd, &kept, &cap, &buf[i]) != 0) {
				d_log("race_delete_entry: out of memory\n");
				close(fd);
				free(tmprd);
				return 0;
			}
		}
		if (rem != 0) {
			dirty = 1;
			break;
		}
		if (nrecs == 0)
			break;
	}

	close(fd);

	if (dirty && rewrite_racedata(path, tmprd, kept) != 0)
		d_log("race_delete_entry: rewrite(%s): %s\n", path, strerror(errno));

	free(tmprd);
	return removed;
}

struct race_batch {
	RACEDATA	*recs;
	size_t		 len;
	size_t		 cap;
	struct sfvmap	 idx;	/* key (exact or lowercase fname) -> crc32 holds record index */
	int		 dirty;
};

static char *
race_batch_key(char *key, size_t size, const char *name)
{
	strlcpy(key, name, size);
#if (sfv_cleanup_lowercase)
	strtolower(key);
#endif
	return key;
}

struct race_batch *
race_batch_open(const char *path)
{
	struct race_batch *rb;
	int fd;
	RACEDATA buf[64];
	char key[NAMEMAX + 2];
	size_t nrecs, rem, i;

	rb = calloc(1, sizeof(*rb));
	if (!rb)
		return NULL;
	if (!path || (fd = open(path, O_RDONLY)) == -1)
		return rb;

	for (;;) {
		if (read_racedata_chunk(fd, buf, 64, &nrecs, &rem) == -1)
			break;
		for (i = 0; i < nrecs; i++) {
			size_t pos = rb->len;
			buf[i].fname[NAMEMAX - 1] = '\0';
			if (append_racedata(&rb->recs, &rb->len, &rb->cap, &buf[i]) != 0) {
				close(fd);
				race_batch_free(rb);
				return NULL;
			}
			if (sfvmap_put(&rb->idx, race_batch_key(key, sizeof(key), buf[i].fname), buf[i].fname, (unsigned int)pos) != 0) {
				close(fd);
				race_batch_free(rb);
				return NULL;
			}
		}
		if (rem != 0) {
			rb->dirty = 1;
			break;
		}
		if (nrecs == 0)
			break;
	}
	close(fd);
	return rb;
}

int
race_batch_has(const struct race_batch *rb, const char *fname)
{
	char key[NAMEMAX + 2];
	const struct sfventry *e;

	if (!rb || !fname)
		return 0;
	e = sfvmap_get(&rb->idx, race_batch_key(key, sizeof(key), fname));
	if (!e || e->crc32 >= rb->len)
		return 0;
	return (rb->recs[e->crc32].status == F_CHECKED &&
		strncmp(rb->recs[e->crc32].fname, fname, NAME_MAX) == 0) ? 1 : 0;
}

void
race_batch_put(struct race_batch *rb, const struct VARS *raceI, unsigned int crc, unsigned char status)
{
	RACEDATA rd;
	char key[NAMEMAX + 2];
	const struct sfventry *e;

	if (!rb)
		return;
	bzero(&rd, sizeof(rd));
	rd.status = status;
	rd.crc32 = crc;
	strlcpy(rd.fname, raceI->file.name, NAMEMAX);
	strlcpy(rd.uname, raceI->user.name, 24);
	strlcpy(rd.group, raceI->user.group, 24);
	rd.size = raceI->file.size;
	rd.speed = raceI->file.speed;
	rd.start_time = raceI->total.start_time;

	race_batch_key(key, sizeof(key), rd.fname);
	e = sfvmap_get(&rb->idx, key);
	if (e && e->crc32 < rb->len) {
		rb->recs[e->crc32] = rd;
		rb->dirty = 1;
		return;
	}
	if (append_racedata(&rb->recs, &rb->len, &rb->cap, &rd) == 0) {
		sfvmap_put(&rb->idx, key, rd.fname, (unsigned int)(rb->len - 1));
		rb->dirty = 1;
	}
}

int
race_batch_flush(struct race_batch *rb, const char *path)
{
	if (!rb || !path || !rb->dirty)
		return 0;
	if (rewrite_racedata(path, rb->recs, rb->len) != 0)
		return -1;
	rb->dirty = 0;
	return 0;
}

void
race_batch_free(struct race_batch *rb)
{
	if (!rb)
		return;
	sfvmap_free(&rb->idx);
	free(rb->recs);
	free(rb);
}

struct dir_markers {
	struct sfvmap map;
};

struct dir_markers *
dir_markers_scan(void)
{
	struct dir_markers *dm;
	DIR *dir;
	struct dirent *dp;
	char key[NAMEMAX + 8];

	dm = calloc(1, sizeof(*dm));
	if (!dm)
		return NULL;
	dir = opendir(".");
	if (!dir) {
		free(dm);
		return NULL;
	}
	while ((dp = readdir(dir))) {
		size_t dlen = strlen(dp->d_name);
		if ((dlen > 8 && strcasecmp(dp->d_name + dlen - 8, "-missing") == 0) ||
		    (dlen > 4 && strcasecmp(dp->d_name + dlen - 4, ".bad") == 0)) {
			if (sfvmap_put(&dm->map, lenient_key(key, sizeof(key), dp->d_name), dp->d_name, 0) != 0) {
				closedir(dir);
				dir_markers_free(dm);
				return NULL;
			}
		}
	}
	closedir(dir);
	return dm;
}

void
dir_markers_unlink(const struct dir_markers *dm, const char *s)
{
	char missing[NAMEMAX + 8], bad[NAMEMAX + 4], key[NAMEMAX + 8];
	int need_missing, need_bad;
	const struct sfventry *e;

	if (!dm) {
		unlink_missing((char *)s);
		return;
	}
	snprintf(missing, sizeof(missing), "%s-missing", s);
	need_missing = (unlink(missing) != 0);
#if (sfv_cleanup_lowercase)
	if (need_missing) {
		strtolower(missing);
		need_missing = (unlink(missing) != 0);
	}
#endif
	snprintf(bad, sizeof(bad), "%s.bad", s);
	need_bad = (unlink(bad) != 0);
#if (sfv_cleanup_lowercase)
	if (need_bad) {
		strtolower(bad);
		need_bad = (unlink(bad) != 0);
	}
#endif
#if (sfv_lenient || sfv_cleanup_lowercase)
	if (need_missing && dm->map.len) {
		e = sfvmap_get(&dm->map, lenient_key(key, sizeof(key), missing));
		if (e)
			unlink(e->fname);
	}
	if (need_bad && dm->map.len) {
		e = sfvmap_get(&dm->map, lenient_key(key, sizeof(key), bad));
		if (e)
			unlink(e->fname);
	}
#else
	(void)key;
	(void)e;
	(void)need_missing;
	(void)need_bad;
#endif
}

void
dir_markers_free(struct dir_markers *dm)
{
	if (!dm)
		return;
	sfvmap_free(&dm->map);
	free(dm);
}
