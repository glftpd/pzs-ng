#include <errno.h>
#include <signal.h>
#include <fnmatch.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "zsfunctions.h"

#include "ng-version.h"

#include "abs2rel.h"

#ifdef _WITH_SS5
#include "constants.ss5.h"
#else
#include "constants.h"
#endif

#include "convert.h"
#include "race-file.h"
#include "crc.h"

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifndef HAVE_STRLCPY
# include "strl/strl.h"
#endif

#include <stdarg.h>

int		num_groups = 0, num_users = 0;

#ifdef USING_GLFTPD
        /* Only under glftpd do we have a uid/gid-lookup, so these
         * are only needed there. */
struct USER   **user;
struct GROUP  **group;
#endif

void vd_log(const char *, va_list);

void
vd_log(const char *fmt, va_list ap)
{
	time_t		timenow;
	FILE           *file;
#if defined(debug_logfile)
	static char	debugname[] = debug_logfile;
#elif ( debug_altlog == TRUE )
	static char	debugpath[PATH_MAX];
	static char	debugname[PATH_MAX];
#else
	static char	debugname[] = ".debug";
#endif

	timenow = time(NULL);

#if !defined(debug_logfile) && ( debug_altlog == TRUE )
	if (getcwd(debugpath, PATH_MAX) == NULL)
		debugpath[0] = '\0';
	/* Never call safe_snprintf() here: on truncation it calls d_log(),
	 * recursing back into vd_log() until the stack overflows. */
	if ((size_t)snprintf(debugname, sizeof(debugname), "%s/%s/debug",
	         storage, debugpath) >= sizeof(debugname))
		return;
#endif

	if ((file = fopen(debugname, "a+"))) {
		char timebuf[32] = "";
		ctime_r(&timenow, timebuf);
		fprintf(file, "%.24s - %.6d - %s - ", timebuf, getpid(), NG_VERSION);
		vfprintf(file, fmt, ap);
		fclose(file);
#if ( debug_announce == TRUE)
	} else {
		printf("DEBUG: ");
		vprintf(fmt, ap);
	}
#else
	}
#endif
	chmod(debugname, 0666);
}

void 
d_log(char *fmt,...)
{
#if ( debug_mode == TRUE )
	va_list		ap;
#endif

	if (fmt == NULL)
		return;
#if ( debug_mode == TRUE )
	va_start(ap, fmt);
	vd_log(fmt, ap);
	va_end(ap);
#endif
	return;
}

void
d_log_ext(char *fname, char *fmt, ...)
{
#if ( debug_mode == TRUE )
	va_list		ap;
	char buffer[256];
	char *new_fmt;
#endif

	if (fmt == NULL)
		return;
#if ( debug_mode == TRUE )
	va_start(ap, fmt);
	
	int res = snprintf(buffer, sizeof(buffer), "%s: %s", fname, fmt);
	if (res < 0 || (size_t) res >= sizeof(buffer)) {
		new_fmt = fmt;
	} else {
		new_fmt = buffer;
	}

	vd_log(new_fmt, ap);
	va_end(ap);
#else
	(void)fname;
#endif
}
/*
 * create_missing - create a <filename>-missing 0byte file.
 * Last revised by: js
 *        Revision: 1218
 */
void 
create_missing(char *f)
{
	char		fname[NAME_MAX];

	snprintf(fname, NAME_MAX, "%s-missing", f);
	createzerofile(fname);
}

/*
 * findfileext - find a filename with a matching extension in current dir.
 * Last Modified by: d1
 *         Revision: r1 (2002.01.16)
 */
char *
findfileext(DIR *dir, char *fileext)
{
	int			k;
	static struct dirent	*dp;

	errno = 0;
	rewinddir(dir);
	while ((dp = readdir(dir))) {
		if ((k = NAMLEN(dp)) < 4)
			continue;
		if (strcasecmp(dp->d_name + k - strlen(fileext), fileext) == 0) {
			return dp->d_name;
		}
	}

	if (errno)
		d_log("zsfunctions.c: findfileext() - readdir(dir) returned an error: %s\n", strerror(errno));

	return NULL;
}
/*
 * findfileextfromlist - find a filename with a matching extension
 *                      from a given list in the given dir.
 * Last Modified by: Sked 2011.12.06 (YYYY.MM.DD)
 */
char *
findfileextfromlist(DIR *dir, char *extlist)
{
	int pos = 1;
	char *filename = NULL;
	char *buf = NULL;

	buf = ng_realloc2(buf, (strlen(extlist) + 2) * sizeof(char), 0, 1, 1);
	buf[0] = '.';

	do {
		switch (*extlist) {
			case '\0':
			case ',':
				buf[pos] = '\0';
				if ((filename = findfileext(dir, buf)) != NULL) {
					ng_free(buf);
					return filename;
				}
				pos = 1;
				break;
			default:
				buf[pos] = *extlist;
				++pos;
				break;
		}
	} while (*extlist++);

	ng_free(buf);

	return NULL;
}

/* Description: Returns the name of the first file whose extension matches
 * one of those in "filetypes", either in the given "dir" or a subdir of "dir"
 * matching one in "subdirs".
 * Arguments: dir= the directory to search in
 *            filetypes= comma-seperated list of fileextensions
 *            subdirs= comma-seperated list of dirnames
 * Last modified: 2015.08.09 by Sked
 */
char *
findfileextsub(const char *dir, char *filetypes, char *subdirs)
{
	DIR *d, *subd;
	char cwd[1024], *ext;
	static struct dirent *dp, *dp2;
	static char found[NAME_MAX + 1];	/* dp2 is gone after closedir() */

        errno = 0;

	if((d=opendir(dir)) == NULL) {
		d_log("zsfunctions.c: findfileextsub() - opendir(%s) returned an error: %s\n", dir, strerror(errno));
		return NULL;
	}

	while ((dp = readdir(d))) {
		if (strcmp(dp->d_name, ".") && strcmp(dp->d_name, ".."))  {
			if (strcomp(subdirs, dp->d_name)) {
				struct stat attr;
				snprintf(cwd, sizeof(cwd), "%s/%s", dir, dp->d_name);
				if (stat(cwd, &attr) == -1) {
					d_log("zsfunctions.c: findfileextsub() - stat(%s) returned an error: %s\n", cwd, strerror(errno));
					closedir(d);
					return NULL;
				}
				if (S_ISDIR(attr.st_mode)) {
					if ((subd = opendir(cwd)) == NULL) {
						d_log("zsfunctions.c: findfileextsub() - opendir(%s) returned an error: %s\n", dir, strerror(errno));
						closedir(d);
						return NULL;
					} else {
						while ((dp2 = readdir(subd))) {
							if (strcmp(dp2->d_name, ".") && strcmp(dp2->d_name, "..")) {
								if ((ext = strrchr(dp2->d_name, '.')) == NULL)
									ext = dp2->d_name + NAMLEN(dp2) - 1;
								++ext;
								if (strcomp(filetypes, ext)) {
									strlcpy(found, dp2->d_name, sizeof(found));
									closedir(subd);
									closedir(d);
									return found;
								}
							}
						}
						closedir(subd);
					}
				}
			}
		}
	}

	if (errno) {
		d_log("zsfunctions.c: findfileextsub() - readdir(d) returned an error: %s\n", strerror(errno));
	}
	if (closedir(d)) {
		d_log("zsfunctions.c: findfileextsub() - closedir(d) returned an error: %s\n", strerror(errno));
	}

	return NULL;
}

int
check_dupefile_ex(DIR *dir, const char *fname, int *has_bad)
{
	int			 found = 0;
	struct dirent		*dp;
	size_t			 fnlen = strlen(fname);

	if (has_bad)
		*has_bad = 0;
	errno = 0;

	rewinddir(dir);
	while ((dp = readdir(dir))) {
		size_t dlen = strlen(dp->d_name);

		if (dlen == fnlen && strcasecmp(dp->d_name, fname) == 0) {
			found++;
			if (!has_bad && found > 1)
				break;
		}
		if (has_bad && !*has_bad && dlen > 4 && dp->d_name[dlen - 4] == '.' &&
		    strcasecmp(dp->d_name + dlen - 4, ".bad") == 0)
			*has_bad = 1;
	}

	if (errno)
		d_log("zipscript-c: check_dupefile() - readdir(dir) returned an error: %s\n", strerror(errno));

	return (found - 1);
}

int
check_dupefile(DIR *dir, char *fname)
{
	return check_dupefile_ex(dir, fname, NULL);
}


/*
 * findfileextparent - find a filename with a matching extension in parent dir.
 * Last Modified by: psxc
 *         Revision: ?? (2004.10.06)
 */
char           *
findfileextparent(DIR *dir, char *fileext)
{
	int			k;
	static struct dirent	*dp;

        errno = 0;

	rewinddir(dir);
	while ((dp = readdir(dir))) {
		if ((k = NAMLEN(dp)) < 4)
			continue;
		if (strcasecmp(dp->d_name + k - 4, fileext) == 0) {
			return dp->d_name;
		}
	}

        if (errno)
            d_log("zipscript-c: findfileextparent() - readdir(dir) returned an error: %s\n", strerror(errno));

	return NULL;
}

/*
 * findfileextcount - count files with given extension
 * Last Modified by: daxxar
 *         Revision: ?? (2003.12.11)
 */
int 
findfileextcount(DIR *dir, char *fileext)
{
	int		fnamelen, c = 0;
	struct dirent	*dp;

        errno = 0;

	rewinddir(dir);
	while ((dp = readdir(dir))) {
		if ((fnamelen = NAMLEN(dp)) < 4)
			continue;
		if (!strcasecmp((dp->d_name + fnamelen - 4), fileext))
			c++;
	}

        if (errno)
            d_log("zipscript-c: findfileextparent() - readdir(dir) returned an error: %s\n", strerror(errno));

	return c;
}

int 
file_count(DIR *dir)
{
	int		c = 0;
	struct dirent	*dp;
	char		*fp;

	rewinddir(dir);
	while ((dp = readdir(dir))) {
		fp = dp->d_name + NAMLEN(dp) - 4;
		if (*dp->d_name == '.')
			continue;
		if (strcomp(ignored_types, fp) || strcomp(allowed_types, fp))
			continue;
		c++;
	}
	return c;
}

/*
 * hexstrtodec - make sure a valid hex number is present in sfv
 * Last modified by: psxc
 *         Revision: r1219
 */
unsigned int 
hexstrtodec(char *s)
{
	unsigned int	n = 0;
	unsigned char	r;

	if (((int)strlen(s) > 8 ) || (!(int)strlen(s)))
		return 0;

	while (1) {
		if ((unsigned char)*s >= 48 && (unsigned char)*s <= 57) {
			r = 48;
		} else if ((unsigned char)*s >= 65 && (unsigned char)*s <= 70) {
			r = 55;
		} else if ((unsigned char)*s >= 97 && (unsigned char)*s <= 102) {
			r = 87;
		} else if ((unsigned char)*s == 0) {
			return n;
		} else {
			return 0;
		}
		n <<= 4;
		n += *s++ - r;
	}
}

/*
 * selector - dangling links
 * Last modified by: js(?)
 *         Revision: ??
 */
/*
 * dangling links
 */
#if defined(__linux__)
int 
selector(const struct dirent *d)
#elif defined(__NetBSD__)
	int		selector   (const struct dirent *d)
#else
int 
selector(struct dirent *d)
#endif
{
	struct stat	st;
	if ((stat(d->d_name, &st) < 0))
		return 0;
	return 1;
}

/*
 * del_releasedir - remove all files in current dir.
 * Last modified by: psxc
 *         Revision: ??
 */
void 
del_releasedir(DIR *dir, char *relname)
{
	struct dirent *dp;

	while ((dp = readdir(dir)))
		unlink(dp->d_name);
	rmdir(relname);
}


/*
 * strtolower - make a string all lowercase
 * Last modified by: d1
 *         Revision: ?? (2002.01.16)
 */
void 
strtolower(char *s)
{
	while ((*s = tolower(*s)))
		s++;
}

/*
 * space_to_dot - replace spaces with dots
 * Last modified by: psxc
 *         Revision: 2113
 */
void 
space_to_dot(char *s)
{
	while (*s) {
		if (*s == ' ')
			*s = '.';
		s++;
		}
}

/*
 * unlink_missing - remove <filename>-missing and <filename>.bad
 * Last modified by: psxc
 *         Revision: r1221
 */
void
unlink_missing_ex(char *s, int check_bad)
{
	char		missing[NAMEMAX + 8], bad[NAMEMAX + 4];
	int		need_missing, need_bad = 0;

	snprintf(missing, sizeof(missing), "%s-missing", s);
	need_missing = (unlink(missing) != 0);
#if (sfv_cleanup_lowercase)
	if (need_missing) {
		strtolower(missing);
		need_missing = (unlink(missing) != 0);
	}
#endif

	if (check_bad) {
		snprintf(bad, sizeof(bad), "%s.bad", s);
		need_bad = (unlink(bad) != 0);
#if (sfv_cleanup_lowercase)
		if (need_bad) {
			strtolower(bad);
			need_bad = (unlink(bad) != 0);
		}
#endif
	}

#if (sfv_lenient || sfv_cleanup_lowercase)
	if (need_missing || need_bad) {
		DIR		*dir = opendir(".");
		struct dirent	*dp;
		size_t		mlen = strlen(missing);
		size_t		blen = need_bad ? strlen(bad) : 0;

		while (dir && (need_missing || need_bad) && (dp = readdir(dir))) {
			size_t dlen = strlen(dp->d_name);

			if (need_missing && dlen == mlen && lenient_compare(dp->d_name, missing)) {
				unlink(dp->d_name);
				need_missing = 0;
			} else if (need_bad && dlen == blen && lenient_compare(dp->d_name, bad)) {
				unlink(dp->d_name);
				need_bad = 0;
			}
		}
		if (dir)
			closedir(dir);
	}
#else
	(void)need_missing;
	(void)need_bad;
#endif
}

void
unlink_missing(char *s)
{
	unlink_missing_ex(s, 1);
}

/*
 * israr - define a file as rar.
 * Last modified by: d1
 *         Revision: ?? (2002.01.16)
 */
char 
israr(char *fileext)
{
	if ((*fileext == 'r' || *fileext == 's' || *fileext == 't' || *fileext == 'u' || *fileext == 'v' || *fileext == 'w' || *fileext == 'x' || isdigit(*fileext)) &&
	    ((isdigit(*(fileext + 1)) && isdigit(*(fileext + 2))) ||
	     (*(fileext + 1) == 'a' && *(fileext + 2) == 'r')) &&
	    *(fileext + 3) == 0)
		return 1;
	return 0;
}

/*
 * Created    : 02.20.2002 Author     : dark0n3
 * 
 * Description: Checks if file is known mpeg/avi file
 */
/*
 * Obsolete - commented out - will be removed.
char 
isvideo(char *fileext)
{
	switch (*fileext++) {
		case 'm':
			if (!memcmp(fileext, "pg", 3) ||
			    !memcmp(fileext, "peg", 4) ||
			    !memcmp(fileext, "2v", 3) ||
			    !memcmp(fileext, "2p", 3))
				return 1;
			break;
		case 'a':
			if (!memcmp(fileext, "vi", 3))
				return 1;
			break;
	}

	return 0;
}
 */

/*
 * Modified: 2004-11-17 (psxc) - added support to modify the chars used in the progressbar
 */
void 
buffer_progress_bar(struct VARS *raceI)
{
	int		n;

	raceI->misc.progress_bar[14] = 0;	if (raceI->total.files > 0) {
		for (n = 0; n < (raceI->total.files - raceI->total.files_missing) * 14 / raceI->total.files; n++)
			raceI->misc.progress_bar[n] = *charbar_filled;
		for (; n < 14; n++)
			raceI->misc.progress_bar[n] = *charbar_missing;
	}
}

/*
 * Modified: 01.16.2002
 */
void 
move_progress_bar(unsigned char delete, struct VARS *raceI, struct USERINFO **userI, struct GROUPINFO **groupI)
{
#if ( status_bar_type == BAR_OFF )
	if (!delete)
		return;
#endif
	char           *bar;
	char	       *delbar = 0, regbuf[100];
	int		m = 0, regret;
	regex_t		preg;
	regmatch_t	pmatch[1];

	DIR		*dir;
	struct dirent *dp;

	if (!delete && !raceI->total.files)
		return;

	if (raceI->misc.release_type == RTYPE_AUDIO) {
		d_log("move_progress_bar: del_progressmeter_audio: %s\n", del_progressmeter_audio);
		delbar = convert_sitename(del_progressmeter_audio);
	} else {
		d_log("move_progress_bar: del_progressmeter: %s\n", del_progressmeter);
		delbar = convert_sitename(del_progressmeter);
	}
	d_log("move_progress_bar: delbar: %s\n", delbar);
	regret = regcomp(&preg, delbar, REG_NEWLINE | REG_EXTENDED);
	if (!regret) {
		if ((dir = opendir("."))) {

			if (delete) {
				while ((dp = readdir(dir))) {
					if (dp->d_name[0] == '.' && (dp->d_name[1] == '\0' || (dp->d_name[1] == '.' && dp->d_name[2] == '\0')))
						continue;
#if ( status_bar_type == BAR_DIR ) && defined(_DIRENT_HAVE_D_TYPE)
					if (dp->d_type != DT_DIR && dp->d_type != DT_UNKNOWN)
						continue;
#endif
					if (dp->d_name[0] && regexec(&preg, dp->d_name, 1, pmatch, 0) == 0) {
						d_log("move_progress_bar: Found progress bar, removing\n");
						remove(dp->d_name);
						*dp->d_name = 0;
						m = 1;
					}
				}
				if (!m)
					d_log("move_progress_bar: Progress bar could not be deleted, not found!\n");
			} else {
				if (raceI->misc.release_type == RTYPE_AUDIO)
					bar = convert(raceI, userI, groupI, progressmeter_audio);
				else
					bar = convert(raceI, userI, groupI, progressmeter);
				while ((dp = readdir(dir))) {
					if (dp->d_name[0] == '.' && (dp->d_name[1] == '\0' || (dp->d_name[1] == '.' && dp->d_name[2] == '\0')))
						continue;
#if ( status_bar_type == BAR_DIR ) && defined(_DIRENT_HAVE_D_TYPE)
					if (dp->d_type != DT_DIR && dp->d_type != DT_UNKNOWN)
						continue;
#endif
					/* readdir() may return the bar again under the name it was
					 * just renamed to: that one is not an extra bar */
					if (!strcmp(dp->d_name, bar)) {
						if (!m)
							m = 1;
						continue;
					}
					if (dp->d_name[0] && regexec(&preg, dp->d_name, 1, pmatch, 0) == 0) {
						if (!m) {
							d_log("move_progress_bar: Found progress bar, renaming.\n");
							rename(dp->d_name, bar);
							m = 1;
						} else {
							d_log("move_progress_bar: Found (extra) progress bar, removing\n");
							remove(dp->d_name);
							*dp->d_name = 0;
							m = 2;
						}
					}
				}
				if (!m) {
					d_log("move_progress_bar: Progress bar could not be moved, creating a new one now!\n");
					createstatusbar(bar);
				}
			}
			closedir(dir);
		} else
			d_log("move_progress_bar: opendir() failed : %s\n", strerror(errno));
		d_log("move_progress_bar: Freeing regpointer\n");
	} else {
		regerror(regret, &preg, regbuf, sizeof(regbuf));
		d_log("move_progress_bar: regex failed: %s\n", regbuf);
	}
	regfree(&preg);
}

/*
 * Modified: Unknown
 */
char *
findfile(DIR *dir, char *filename)
{
	static char	matched[NAME_MAX + 1];
	struct dirent	*dp;

	if (dir == NULL)
		return NULL;
	rewinddir(dir);
	while ((dp = readdir(dir))) {
//#if (sfv_cleanup_lowercase)
//		if (!strcasecmp(dp->d_name, filename))
//#else
//		if (!strcmp(dp->d_name, filename))
//#endif
		if (lenient_compare(dp->d_name, filename)) {
			/* return the matched name directly; telldir()/seekdir()
			 * round-trips to the *next* entry (or end-of-stream),
			 * making callers unlink the wrong file or deref NULL */
			strlcpy(matched, dp->d_name, sizeof(matched));
			return matched;
		}
	}
	return NULL;
}

void
removedotfiles(DIR *dir)
{
	struct dirent *dp;

	rewinddir(dir);
	while ((dp = readdir(dir)))
		if ((!strncasecmp(dp->d_name, ".", 1)) &&
		    ((int)strlen(dp->d_name) > 2))
			unlink(dp->d_name);
}

char *
findfilename(char *filename, char *dest, struct VARS *raceI)
{
	DIR		*dir;
	struct dirent 	*dp;

	if ((dir = opendir(".")) == NULL)
		return dest;
	while ((dp = readdir(dir))) {
		if ((int)strlen(dp->d_name) && !strcasecmp(dp->d_name, filename)) {
			dest = ng_realloc(dest, (int)sizeof(dp->d_name) + 1, 1, 1, raceI, 0);
			strlcpy(dest, dp->d_name, sizeof(dp->d_name) + 1);
			break;
		}
	}
	closedir(dir);
	return dest;
}

char *
check_nocase_linkname(char *dirname, char *linkname)
{
	DIR		*dir;
	struct dirent 	*dp;
	struct stat	 st;
	char		 probe[PATH_MAX];
	int		 namelength = strlen(linkname);

	/* O(1) fast path: exact-case target directory already exists */
	if (snprintf(probe, sizeof(probe), "%s/%s", dirname, linkname) < (int)sizeof(probe) &&
	    lstat(probe, &st) == 0) {
		d_log("check_nocase_linkname: exact-case hit: %s\n", linkname);
		return linkname;
	}

	if ((dir = opendir(dirname)) == NULL) {
		d_log("check_nocase_linkname: failed to open %s\n", dirname);
		return linkname;
	}
	while ((dp = readdir(dir))) {
		if ((int)strlen(dp->d_name) == namelength && !strcasecmp(dp->d_name, linkname)) {
			d_log("check_nocase_linkname: found match: %s ~= %s\n", dp->d_name, linkname);
			linkname = ng_realloc2(linkname, (int)sizeof(dp->d_name) + 1, 1, 1, 1);
			strlcpy(linkname, dp->d_name, sizeof(dp->d_name) + 1);
			break;
		}
	}
	closedir(dir);
	d_log("check_nocase_linkname: returning %s\n", linkname);
	return linkname;
}

/*
 * First Version: <2011.07.07	???
 * Last update  : 2015.05.07	Sked
 * Description: Removes the completebar and .message-file (as it's not complete anymore, data will change)
 */
void 
removecomplete(int rtype)
{
	char		*mydelbar = 0, *del_completebar = 0, regbuf[100];
	regex_t		preg;
	regmatch_t	pmatch[1];
	int		regret;

	DIR		*dir;
	struct dirent	*dp;

        struct stat     fileinfo;

        if (message_file_name != DISABLED && message_file_name && lstat(message_file_name, &fileinfo) != -1) {
                if (S_ISLNK(fileinfo.st_mode))
                        d_log("removecomplete: message_file_name is a symlink; removing only the symlink (%s)\n", message_file_name);
                unlink(message_file_name);
        }

	switch (rtype) {
		case RTYPE_AUDIO:
			del_completebar = del_audio_completebar;
			break;
		case RTYPE_OTHER:
			del_completebar = del_other_completebar;
			break;
		case RTYPE_RAR:
			del_completebar = del_rar_completebar;
			break;
		case RTYPE_VIDEO:
			del_completebar = del_video_completebar;
			break;
		default:
			del_completebar = del_zip_completebar;
			break;
	}
	/* Check if del_*_completebar exists, is not empty and doesn't equal DISABLED */
	if (del_completebar && *del_completebar && strcmp(del_completebar, "DISABLED")) {
		mydelbar = convert_sitename(del_completebar);
		d_log("removecomplete: del_*_completebar (type: %d): %s\n", rtype, mydelbar);
		regret = regcomp(&preg, mydelbar, REG_NEWLINE | REG_EXTENDED);
		if (!regret) {
			if ((dir = opendir("."))) {
				while ((dp = readdir(dir))) {
					if (regexec(&preg, dp->d_name, 1, pmatch, 0) == 0) {
						if ((int)pmatch[0].rm_so == 0 && (int)pmatch[0].rm_eo == (int)NAMLEN(dp)) {
							remove(dp->d_name);
							*dp->d_name = 0;
						}
					}
				}
				closedir(dir);
			} else
				d_log("removecomplete: opendir failed : %s\n", strerror(errno));
		} else {
			regerror(regret, &preg, regbuf, sizeof(regbuf));
			d_log("move_progress_bar: regex failed: %s\n", regbuf);
		}
		regfree(&preg);
	}
}

/*
 * First Version: <2011.10.05	???
 * Last update  : 2011.12.13	Sked
 * Description: Returns 1 if a given 'path' matches it's start
 *		with a spaceseperated list of paths
 */
short int
matchpath(char *instr, char *path)
{
	int pos = 0, c = 0;

	if ( (int)strlen(instr) < 2 || (int)strlen(path) < 2 ) {
		d_log("matchpath: pathlength(s) too short - returning nomatch (not an error)\n");
		return 0;
	}

	do {
		switch (*instr) {
		case 0:
		case ' ':
			if (pos > 0 && (int)strlen(path) == pos - 1 && *(path + pos - 2) != '/' && *(instr - 1) == '/')
				c = 1;
			if (pos > 0 && !strncmp(instr - pos, path, pos - c)) {
				if (*(instr - 1) == '/')
					return 1;
				if ((int)strlen(path) >= pos) {
					if (*(path + pos) == '/' || *(path + pos) == '\0')
						return 1;
				} else
					return 1;
			}
			c = 0;
			pos = 0;
			break;
		default:
			++pos;
			break;
		}
	} while (*instr++);

	return 0;
}

/*
 * Modified: 2012.09.16 (YYYY.MM.DD)
 * by Skeddie
 */
short int 
strcomp(char *instr, char *searchstr)
{
	int		pos = 0,	k;

	k = (int)strlen(searchstr);

	/* Don't check if k==0 so we can check an empty searchstr is present.
		"instr" will have ",text" or "text,,text" or "text," */
	if ( (int)strlen(instr) == 0 )
		return 0;

	do {
		switch (*instr) {
		case 0:
		case ',':
			if (k == pos && !strncasecmp(instr - pos, searchstr, pos)) {
				return 1;
			}
			pos = 0;
			break;
		default:
			pos++;
			break;
		}
	} while (*instr++);
	return 0;
}

/*
 * Given a space-seperated list of strings (arg1),
 * check if any is a part of a given string (arg2)
 * Modified: 2016.05.28 (YYYY.MM.DD)
 * by Sked
 */
short int 
matchpartialpath(char *instr, char *path)
{
	int	pos = 0, i;
	int	plen = (int)strlen(path);
	char	partstring[plen + 2];

	if (*(path + plen) == '/')
		sprintf(partstring, "%s", path);
	else {
		sprintf(partstring, "%s/", path);
		++plen;
	}

	do {
		switch (*instr) {
		case 0:
		case ' ':
			for (i = 0; pos + i <= plen; ++i) {
				if (!strncasecmp(instr - pos, partstring + i, pos))
					return 1;
			}
			pos = 0;
			break;
		default:
			++pos;
			break;
		}
	} while (*instr++);
	return 0;
}

/*
 * Given a comma-seperated list of strings (arg1),
 * check if any is a part of a given string (arg2)
 * when surrounded by any chars of a given string.
 * Modified: 2011.07.13 (YYYY.MM.DD)
 * by Sked
 */
short int 
matchpartialdirname(char *parts, char *dirname, char *dividers)
{
	int	pos = 0;
	int	i, k, l, hit;

	k = (int)strlen(dirname);
	l = (int)strlen(dividers);

	if ( (int)strlen(parts) == 0 || k == 0 )
		return 0;

	d_log("matchpartialdirname: parts: %s.\n", parts);
	d_log("matchpartialdirname: dirname: %s.\n", dirname);
	d_log("matchpartialdirname: dividers: %s.\n", dividers);

	do {
		switch (*parts) {
		case 0:
		case ',':
			do {
				hit = 0;
				i = 0;
				while (i<l && !hit) {
					if (dirname[0] && dividers[i] == dirname[0]) {
						hit = 1;
					}
					++i;
				}
				if (!l || hit) {
					if (dirname[hit] && !strncasecmp(parts - pos, dirname + hit, pos)) {
						d_log("matchpartialdirname: We have a hit, checking ending divider with char: %c.\n", dirname[pos + 1]);
						if (!l) return 1;
						for (i=0;i<l;++i) {
							if (dirname[pos + 1] && dividers[i] == dirname[pos + 1]) {
								return 1;
							}
						}
					}
				}
			} while (*dirname++);
			pos = 0;
			dirname -= (k + 1);
			break;
		default:
			++pos;
			break;
		}
	} while (*parts++);
	return 0;
}

/* check for matching subpath
   psxc - 2004-12-18
 */
short int 
subcomp(char *directory, char *basepath)
{
	int 	k = (int)strlen(directory);
	int	m = (int)strlen(subdir_list);
	char	tstring[m + 1];
	char	bstring[k + 1];
	char	*tpos, *startpos, *endpos, *midpos;
	int	sublen = 0, dirlen = 0, seeklen = 0;

	if ( k < 2 )
		return 0;

	if (basepath)	/* optional: NULL only asks whether we are in a subdir */
		bzero(basepath, k + 1);

	tpos = strrchr(directory, '/');
	if (tpos)
		strncpy(bstring, tpos + 1, k + 1);
	else
		strncpy(bstring, directory, k + 1);

	dirlen = strlen(bstring);
	strncpy(tstring, subdir_list, m + 1);
	startpos = tstring;
	do {
		endpos = strchr(startpos, ',');
		if (endpos)
			*endpos = '\0';
		else
			endpos = strchr(startpos, '\0');

		seeklen = strlen(startpos);
		if (!seeklen)
			break;

		midpos = strchr(startpos, '?');
		if (midpos)
			*midpos = '\0';

		sublen = strlen(startpos);
		if (!sublen)
			break;
		if ((sublen <= dirlen) && (dirlen <= seeklen) && !strncasecmp(bstring, startpos, sublen)) {
			d_log("subcomp: we are in a subdir.\n");
			if (basepath) {
				if (tpos)
					strncpy(basepath, directory, tpos - directory);
				else
					strncpy(basepath, directory, k + 1);
			}
			return 1;
		}
		startpos = endpos + 1;
		if (startpos >= (tstring + m))
			break;
	} while (1);
	d_log("subcomp: not in subdir.\n");
	if (basepath)
		strncpy(basepath, directory, k + 1);
	return 0;
}

/* Checks if file exists */
short int 
fileexists(char *f)
{
	if (access(f, R_OK) == -1)
		return 0;
	return 1;

}

/* Create symbolic link (related to audio genre/year/group etc)
 * Last modified by: psxc
 *         Revision: r1228
 */

static int safe_sort_name(const char *s)
{
	const char *p;

	if (!s || !*s)
		return 0;
	for (p = s; *p; p++) {
		if ((unsigned char)*p < 32 || *p == '/')
			return 0;
	}
	if (s[0] == '.' && (s[1] == '\0' || (s[1] == '.' && s[2] == '\0')))
		return 0;
	return 1;
}

void 
createlink(char *factor1, char *factor2, char *source, char *ltarget)
{

#if ( userellink == 1 )
	char		result	[MAXPATHLEN];
#endif
	char		org	[PATH_MAX];
	char	       *target = org;
	int		l1, l2, l3;
	struct stat linkStat;

	if (factor1 == NULL || factor2 == NULL || source == NULL || ltarget == NULL) {
		d_log("zsfunctions.c: createlink() - received a null value as one of the arguments: (%s, %s, %s, %s)\n", factor1, factor2, source, ltarget);
		return;
	}

	if (!safe_sort_name(factor2) || !safe_sort_name(ltarget)) {
		d_log("createlink: refusing unsafe sort factor (%s, %s)\n", factor2, ltarget);
		return;
	}

	l1 = (int)strlen(factor1) + 1,
	l2 = (int)strlen(factor2) + 1,
	l3 = (int)strlen(ltarget) + 1;
	memcpy(target, factor1, l1);
	target += l1 - 1;
	if (*(target - 1) != '/') {
		*(target) = '/';
		target += 1;
	}
	memcpy(target, factor2, l2);
	target += l2;
	memcpy(target - 1, "/", 2);

#if (spaces_to_dots)
	space_to_dot(org);
#endif
	if (lstat(org, &linkStat) == -1) {
		if (mkdir(org, 0777) == -1)
			d_log("createlink: Failed to mkdir -m777 %s : %s\n", org, strerror(errno));
	} else
		d_log("createlink: Looks like %s already exists - will not create it.\n", org);

	if (access(org, W_OK) == -1)
		d_log("createlink: Warning: May be a problem with linking to %s : %s\n", org, strerror(errno));

#if ( userellink == 1 )
	abs2rel(source, org, result, MAXPATHLEN);
#endif

	memcpy(target, ltarget, l3);

# if ( delete_old_link == TRUE )
	if (lstat(org, &linkStat) != -1 && S_ISLNK(linkStat.st_mode))
		if (unlink(org) == -1)
			d_log("createlink: Failed to unlink '%s' : %s\n", org, strerror(errno));
# endif


#if ( userellink == 1 )
	if (symlink(result, org) == -1)
		d_log("createlink: Failed to symlink %s -> %s : %s\n", result, org, strerror(errno));
#else
	if (symlink(source, org) == -1)
		d_log("createlink: Failed to symlink %s -> %s : %s\n", source, org, strerror(errno));
#endif
}


/* an sfv is a short text file; readsfv_ffile() refuses anything larger */
#define MAX_SFV_SIZE	(16 * 1024 * 1024)

static unsigned int
zs_fnv1a(const char *s)
{
	unsigned int h = 2166136261u;
	while (*s) {
		h ^= (unsigned char)*s++;
		h *= 16777619u;
	}
	return h;
}

static char *
zs_lenient_key(char *key, size_t size, const char *name)
{
#if (sfv_lenient)
	char *p;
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

void 
readsfv_ffile(struct VARS *raceI)
{
	int		fd, line_start = 0, index_start,
			ext_start, n, len;
	char		*buf = NULL, *fname;
	char		**slots = NULL, key[NAMEMAX + 8];
	size_t		cap = 0, slen = 0, si;
	int		indexed = 0;

	DIR		*dir;

	fd = open(raceI->file.name, O_RDONLY);
	if (fd == -1) {
		d_log("readsfv_ffile: Failed to open() %s: %s\n", raceI->file.name, strerror(errno));
		return;
	}
	/* an sfv is a short text file; refuse sizes that cannot be one */
	if (raceI->file.size < 0 || raceI->file.size > MAX_SFV_SIZE) {
		d_log("readsfv_ffile: %s is too large to be an sfv (%lld bytes)\n", raceI->file.name, (long long)raceI->file.size);
		close(fd);
		return;
	}
	buf = ng_realloc(buf, raceI->file.size + 2, 1, 1, raceI, 1);
	if ((len = read(fd, buf, raceI->file.size)) == -1) {
		d_log("readsfv_ffile: Failed to read() %s: %s\n", raceI->file.name, strerror(errno));
		len = 0;
	}
	close(fd);

	dir = opendir(".");
	if (dir) {
		struct dirent *dp;
		indexed = 1;
		while ((dp = readdir(dir))) {
			size_t idx, mask;
			char *kcopy;
			zs_lenient_key(key, sizeof(key), dp->d_name);
			if (slen * 2 >= cap) {
				size_t new_cap = cap ? cap * 2 : 64;
				char **ns = calloc(new_cap, sizeof(*ns));
				if (!ns) {
					indexed = 0;
					break;
				}
				mask = new_cap - 1;
				for (si = 0; si < cap; si++) {
					if (slots[si]) {
						idx = (size_t)zs_fnv1a(slots[si]) & mask;
						while (ns[idx])
							idx = (idx + 1) & mask;
						ns[idx] = slots[si];
					}
				}
				free(slots);
				slots = ns;
				cap = new_cap;
			}
			mask = cap - 1;
			idx = (size_t)zs_fnv1a(key) & mask;
			while (slots[idx]) {
				if (!strcmp(slots[idx], key))
					break;
				idx = (idx + 1) & mask;
			}
			if (!slots[idx]) {
				kcopy = strdup(key);
				if (!kcopy) {
					indexed = 0;
					break;
				}
				slots[idx] = kcopy;
				slen++;
			}
		}
	}

	for (n = 0; n <= len; n++) {
		if (buf[n] == '\n' || n == len) {
			index_start = n - line_start;
			if (buf[line_start] != ';') {
				while (buf[index_start + line_start] != ' ' && index_start--);
				if (index_start > 0) {
					buf[index_start + line_start] = 0;
					fname = buf + line_start;
					ext_start = index_start;
#if (sfv_cleanup_lowercase == TRUE)
					while ((fname[ext_start] = tolower(fname[ext_start])) != '.' && ext_start > 0)
#else
					while (fname[ext_start] != '.' && ext_start > 0)
#endif
						ext_start--;
					if (fname[ext_start] != '.') {
						ext_start = index_start;
					} else {
						ext_start++;
					}
					index_start++;
					raceI->total.files++;
					if (!strcomp(ignored_types, fname + ext_start) || !strcomp("nfo", fname + ext_start)) {
						int found = 0;
						if (indexed && cap) {
							size_t mask = cap - 1;
							size_t idx = (size_t)zs_fnv1a(zs_lenient_key(key, sizeof(key), fname)) & mask;
							while (slots[idx]) {
								if (!strcmp(slots[idx], key)) {
									found = 1;
									break;
								}
								idx = (idx + 1) & mask;
							}
						} else if (dir) {
							found = (findfile(dir, fname) != NULL);
						}
						if (found) {
							raceI->total.files_missing--;
						}
					}
				}
			}
			line_start = n + 1;
		}
	}
	raceI->total.files_missing = raceI->total.files + raceI->total.files_missing;
	if (raceI->total.files_missing < 0) {
		d_log("readsfv_ffile: GAKK! raceI->total.files_missing < 0\n");
		raceI->total.files_missing = 0;
	}
	for (si = 0; si < cap; si++)
		free(slots[si]);
	free(slots);
	ng_free(buf);
	if (dir)
		closedir(dir);
}

/*
 * Author: ? (????.??.??)
 * Modified: Sked (2013.07.14)
 * Description: Gets info from a given rarfile, at the moment only the compression method.
 */
void 
get_rar_info(char *filename, struct VARS *raceI)
{
	FILE           *file;

	if ((file = fopen(filename, "r"))) {
		fseek(file, 45, SEEK_CUR);
		if (!fread(&raceI->file.compression_method, 1, 1, file)) {
			d_log("get_rar_info: Failed to fread() %s.\n", filename);
		}

		if ( ! (( 47 < raceI->file.compression_method ) && ( raceI->file.compression_method < 54 )) )
			raceI->file.compression_method = 88;
		fclose(file);
	}
}

/*
 * Modified   : 27.02.2005 Author     : js
 * 
 * Description: Executes external program and returns return value
 * 
 */
int 
execute(char *s)
{
	int	i = 0;

	if ((i = system(s)) == -1)
		d_log("execute (old): %s\n", strerror(errno));
	return i;
}

int
execute_argv(char *const argv[])
{
	int	status = 0;
	pid_t	pid;

	pid = fork();
	if (pid == -1) {
		d_log("execute_argv: fork: %s\n", strerror(errno));
		return -1;
	}
	if (pid == 0) {
		execvp(argv[0], argv);
		_exit(127);
	}
	while (waitpid(pid, &status, 0) == -1) {
		if (errno != EINTR) {
			d_log("execute_argv: waitpid: %s\n", strerror(errno));
			return -1;
		}
	}
	return status;
}

int
unzip_status_ok(int status, int allow_err2)
{
	int	code;

	if (status == -1 || !WIFEXITED(status))
		return 0;
	code = WEXITSTATUS(status);
	if (code == 0)
		return 1;
	return (allow_err2 == TRUE && code <= 2);
}

/* Execute a configured hook script with a single untrusted argument */
int
execute_hook(char *script, char *arg)
{
	char	*argv[4];
	char	argbuf[PATH_MAX * 2];

	if (!script || !arg)
		return -1;
	argv[0] = script;
	snprintf(argbuf, sizeof(argbuf), "%s", arg);
	argv[1] = argbuf;
	argv[2] = NULL;
	return execute_argv(argv);
}

/* Execute a configured hook script with whitespace-separated cookie args */
int
execute_cookies(char *script, char *argline)
{
	char	*argv[64];
	char	buf[PATH_MAX * 2];
	char	*p;
	int	argc = 0;

	if (!script)
		return -1;
	argv[argc++] = script;
	if (argline) {
		snprintf(buf, sizeof(buf), "%s", argline);
		for (p = strtok(buf, " \t"); p && argc < 63; p = strtok(NULL, " \t"))
			argv[argc++] = p;
	}
	argv[argc] = NULL;
	return execute_argv(argv);
}

#ifdef USING_GLFTPD
/* Only under glftpd do we have a uid/gid-lookup, so these
 * are only needed there. */
char           *
get_g_name(int gid)
{
	int		n;
	for (n = 0; n < num_groups; n++)
		if ((int)group[n]->id / 100 == (int)gid / 100)
			return group[n]->name;
	return "NoGroup";
}

char           *
get_u_name(int uid)
{
	int		n;
	for (n = 0; n < num_users; n++)
		if (user[n]->id == (unsigned int)uid)
			return user[n]->name;
	return "Unknown";
}

#if (fluffer_xattr_owner == TRUE) && defined(__linux__)
#include <sys/xattr.h>
#include <stdint.h>

/* fluffer gids are plain /etc/group values, so match exactly - get_g_name's
 * id/100 bucket match is a glftpd file-gid quirk and would return whichever
 * group happens to be first in the same hundred-block. */
static char *
get_g_name_exact(gid_t gid)
{
	int		n;
	for (n = 0; n < num_groups; n++)
		if (group[n]->id == gid)
			return group[n]->name;
	return "NoGroup";
}

/* fluffer is single-uid: real st_uid is the daemon on every upload, the
 * uploader lives in the user.ftpd.meta xattr (see docs/xattr-ownership.md).
 * Fills uname/gname from the stamp and returns 1, or returns 0 when the
 * file is unstamped so the caller keeps the st_uid/st_gid fallback
 * (correct for pre-fluffer glftpd archives).
 * Layouts: 56 bytes = uid, gid, owner[32], group[16] (names authoritative,
 * no lookup); 40 bytes = pre-group-name layout, group resolved from gid via
 * the chroot's /etc/group; any other size = no valid stamp. */
int
fluffer_owner(const char *path, char *uname, size_t usize, char *gname, size_t gsize)
{
	struct {
		uint32_t	uid;
		uint32_t	gid;
		char		owner[32];
		char		group[16];
	} __attribute__((packed)) m;
	uint32_t	uid, gid;
	char		owner[32], grp[16] = "";
	ssize_t		n;

	memset(&m, 0, sizeof(m));
	n = getxattr(path, "user.ftpd.meta", &m, sizeof(m));
	if (n == 56 || n == 40) {
		m.owner[31] = '\0';
		m.group[15] = '\0';
		uid = m.uid;
		gid = m.gid;
		strlcpy(owner, m.owner, sizeof(owner));
		if (n == 56)
			strlcpy(grp, m.group, sizeof(grp));
	} else {
		/* legacy triple from early fluffer builds - all three must exist */
		n = getxattr(path, "user.ftpd.owner", owner, sizeof(owner) - 1);
		if (n <= 0 ||
		    getxattr(path, "user.ftpd.uid", &uid, sizeof(uid)) != (ssize_t)sizeof(uid) ||
		    getxattr(path, "user.ftpd.gid", &gid, sizeof(gid)) != (ssize_t)sizeof(gid))
			return 0;
		owner[n] = '\0';
	}
	if (*owner) {
		/* The race tables key users on a 24-byte name; a longer fluffer name
		 * (up to 31) would be truncated and could merge two distinct users.
		 * Don't do it silently. (Widening the on-disk RACEDATA.uname format is
		 * the full fix if fluffer ever accepts >23-char names in production.) */
		if (strlcpy(uname, owner, usize) >= usize)
			d_log("fluffer_owner: owner name '%s' exceeds %zu bytes - distinct long names may merge in race stats\n", owner, usize - 1);
	} else
		strlcpy(uname, get_u_name(uid), usize);
	if (*grp)
		strlcpy(gname, grp, gsize);
	else
		strlcpy(gname, get_g_name_exact(gid), gsize);
	return 1;
}
#endif
#endif

#ifdef USING_GLFTPD
/* Only under glftpd do we have a uid/gid-lookup, so these
 * are only needed there. */

/* Buffer groups file */
int 
buffer_groups(char *groupfile, int setfree)
{
	char           *f_buf = NULL, *g_name;
	gid_t		g_id;
	ssize_t		f_buf_len;
	int		f, n, m, g_n_size, l_start = 0;
	int		GROUPS = 0;
	struct stat	fileinfo;

	if (setfree != 0) {
		for (n = 0; n < setfree; n++) {
			ng_free(group[n]->name);
			ng_free(group[n]);
		}
		ng_free(group);
		return 0;
	}

	f = open(groupfile, O_RDONLY | O_NONBLOCK);
	if (f == -1) {
	    d_log("buffer_groups: open(%s) failed: %s\n", groupfile, strerror(errno));
	    return 0;
	}

	if (fstat(f, &fileinfo) == -1 || fileinfo.st_size <= 0) {
	    d_log("buffer_groups: fstat(%s) failed: %s\n", groupfile, strerror(errno));
	    close(f);
	    return 0;
	}
	f_buf = ng_realloc2(f_buf, fileinfo.st_size, 1, 1, 1);

	f_buf_len = read(f, f_buf, fileinfo.st_size);
	if (f_buf_len <= 0) {
	    d_log("buffer_groups: read(%s) failed: %s\n", groupfile, strerror(errno));
	    ng_free(f_buf);
	    close(f);
	    return 0;
	}

	for (n = 0; n < f_buf_len; n++)
		if (f_buf[n] == '\n')
			GROUPS++;
	if (GROUPS <= 0) {
		close(f);
		ng_free(f_buf);
		return 0;
	}
	group = ng_realloc2(group, GROUPS * sizeof(struct GROUP *), 1, 1, 1);

	for (n = 0; n < f_buf_len; n++) {
		if (f_buf[n] == '\n') {
			f_buf[n] = 0;
			m = l_start;
			while (m < n && f_buf[m] != ':')
				m++;
			if (m != l_start) {
				f_buf[m] = 0;
				g_name = f_buf + l_start;
				g_n_size = m - l_start;
				m = n;
				while (m > l_start && f_buf[m] != ':')
					m--;
				f_buf[m] = 0;
				while (m > l_start && f_buf[m] != ':')
					m--;
				if (m != n && num_groups < GROUPS) {
					g_id = strtol(f_buf + m + 1, NULL, 10);
					group[num_groups] = ng_realloc2(group[num_groups], sizeof(struct GROUP), 1, 1, 1);
					group[num_groups]->name = ng_realloc2(group[num_groups]->name, g_n_size + 1, 1, 1, 1);
					memcpy(group[num_groups]->name, g_name, g_n_size);
					group[num_groups]->name[g_n_size] = '\0';
					group[num_groups]->id = g_id;
					num_groups++;
				}
			}
			l_start = n + 1;
		}
	}

	close(f);
	ng_free(f_buf);
	return num_groups;
}

/* Buffer users file */
int
buffer_users(char *passwdfile, int setfree)
{ 
	char           *f_buf = NULL, *u_name;
	uid_t		u_id;
	ssize_t		f_buf_len;
	int		f, n, m, l, u_n_size, l_start = 0;
	int		USERS = 0;
	struct stat	fileinfo;

	if (setfree != 0) {
		for (n = 0; n < setfree; n++) {
			ng_free(user[n]->name);
			ng_free(user[n]);
		}
		ng_free(user);
		return 0;
	}

	f = open(passwdfile, O_RDONLY | O_NONBLOCK);
	if (f == -1) {
	    d_log("buffer_users: open(%s) failed: %s\n", passwdfile, strerror(errno));
	    return 0;
	}

	if (fstat(f, &fileinfo) == -1 || fileinfo.st_size <= 0) {
	    d_log("buffer_users: fstat(%s) failed: %s\n", passwdfile, strerror(errno));
	    close(f);
	    return 0;
	}
	f_buf = ng_realloc2(f_buf, fileinfo.st_size, 1, 1, 1);

	f_buf_len = read(f, f_buf, fileinfo.st_size);
	if (f_buf_len <= 0) {
	    d_log("buffer_users: read(%s) failed: %s\n", passwdfile, strerror(errno));
	    ng_free(f_buf);
	    close(f);
	    return 0;
	}

	for (n = 0; n < f_buf_len; n++)
		if (f_buf[n] == '\n')
			USERS++;
	if (USERS <= 0) {
		close(f);
		ng_free(f_buf);
		return 0;
	}
	user = ng_realloc2(user, USERS * sizeof(struct USER *), 1, 1, 1);

	for (n = 0; n < f_buf_len; n++) {
		if (f_buf[n] == '\n') {
			f_buf[n] = 0;
			m = l_start;
			while (m < n && f_buf[m] != ':')
				m++;
			if (m != l_start) {
				f_buf[m] = 0;
				u_name = f_buf + l_start;
				u_n_size = m - l_start;
				m = n;
				for (l = 0; l < 4; l++) {
					while (m > l_start && f_buf[m] != ':')
						m--;
					f_buf[m] = 0;
				}
				while (m > l_start && f_buf[m] != ':')
					m--;
				if (m != n && num_users < USERS) {
					u_id = strtol(f_buf + m + 1, NULL, 10);
					user[num_users] = ng_realloc2(user[num_users], sizeof(struct USER), 1, 1, 1);
					user[num_users]->name = ng_realloc2(user[num_users]->name, u_n_size + 1, 1, 1, 1);
					memcpy(user[num_users]->name, u_name, u_n_size);
					user[num_users]->name[u_n_size] = '\0';
					user[num_users]->id = u_id;
					num_users++;
				}
			}
			l_start = n + 1;
		}
	}

	close(f);
	ng_free(f_buf);
	return num_users;
}
#endif

/*
 * First Version: <2012.01.23	???
 * Last update  : 2012.01.23	Sked
 * Description: Returns the size of all the files with a given
 *		3-char fileext, minus a given filesize
 */
off_t
sfv_compare_size(char *fileext, off_t fsize)
{
	int k = 0;
	off_t l = 0;
	struct stat filestat;
	DIR *dir;
	struct dirent *dp;

	if ((dir = opendir(".")) == NULL)
		return 0;

	while ((dp = readdir(dir))) {
		if ((k = NAMLEN(dp)) < 4)
			continue;
		if (strcasecmp(dp->d_name + k - 4, fileext) == 0) {
			if (stat(dp->d_name, &filestat) != 0)
				filestat.st_size = 1;
			l += filestat.st_size;
			continue;
		}
	}

	if ((!(l = l - fsize)) > 0)
		l = 0;

	closedir(dir);

	return l;
}

void
mark_as_bad(char *filename)
{
#if (mark_file_as_bad)
	char	newname[NAME_MAX];

	if (!fileexists(filename)) {
		d_log("mark_as_bad: \"%s\" doesn't exist\n", filename);
		return;
	}
	if (snprintf(newname, sizeof(newname), "%s.bad", filename) >= (int)sizeof(newname)) {
		d_log("mark_as_bad: %s: name too long to add .bad\n", filename);
		return;
	}
	if (rename(filename, newname)) {
		d_log("mark_as_bad: Error - failed to rename %s to %s\n", filename, newname);
	} else {
		createzerofile(filename);
		if (chmod(filename, 0644))
			d_log("mark_as_bad: Failed to chmod %s: %s\n", filename, strerror(errno));
	}
#endif
	d_log("mark_as_bad: File (%s) marked as bad\n", filename);
}

void 
writelog(GLOBAL *g, char *msg, char *status)
{
	FILE           *glfile;
	char		date[32] = "";
	char           *line, *newline;
	time_t		timenow;

	if (g->v.misc.write_log == TRUE && !matchpath(group_dirs, g->l.path)) {
		timenow = time(NULL);
		ctime_r(&timenow, date);
		if (!(glfile = fopen(log, "a+"))) {
			d_log("writelog: fopen(%s): %s\n", log, strerror(errno));
			return;
		}
		line = newline = msg;
		while (1) {
			switch (*newline++) {
			case 0:
				fprintf(glfile, "%.24s %s: \"%s\" %s\n", date, status, g->l.path, line);
				fclose(glfile);
				return;
			case '\n':
				fprintf(glfile, "%.24s %s: \"%s\" %.*s\n", date, status, g->l.path,(int)(newline - line - 1), line);
				line = newline;
				break;
			}
		}
	} else
			d_log("writelog: not writing to %s - path matched with group_dirs: %s\n", log, group_dirs);
}

void
buffer_paths(GLOBAL *g, char path[2][PATH_MAX], int *k, int len)
{
	int		cnt, n = 0;

	/* a shallow path fills fewer than two slots; callers read both */
	path[0][0] = path[1][0] = '\0';
	d_log("buffer_paths: g->l.path=%s\n", g->l.path);
	for (cnt = len; *k && cnt; cnt--) {
		if (g->l.path[cnt] == '/') {
			(*k)--;
			strlcpy(path[*k], g->l.path + cnt + 1, n+1);
			path[*k][n] = 0;
			n = 0;
		} else {
			n++;
		}
	}
}

int
has_nfo_indicator(GLOBAL *g)
{
	int		k = 2;
	char		path[2][PATH_MAX];
	char		*ind;

	if (!g->l.nfo_incomplete)
		return 0;
	buffer_paths(g, path, &k, ((int)strlen(g->l.path) - 1));

	if (matchpath(incomplete_generic1_path, g->l.path))
		ind = incomplete(incomplete_generic1_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	else if (matchpath(incomplete_generic2_path, g->l.path))
		ind = incomplete(incomplete_generic2_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	else
		ind = incomplete(incomplete_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	if (ind && fileexists(ind))
		return 1;
	if (matchpath(incomplete_generic1_path, g->l.path))
		ind = incomplete(incomplete_generic1_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	else if (matchpath(incomplete_generic2_path, g->l.path))
		ind = incomplete(incomplete_generic2_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	else
		ind = incomplete(incomplete_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	return (ind && fileexists(ind)) ? 1 : 0;
}

int
has_sample_indicator(GLOBAL *g)
{
	int		k = 2;
	char		path[2][PATH_MAX];
	char		*ind;

	if (!g->l.sample_incomplete)
		return 0;
	buffer_paths(g, path, &k, ((int)strlen(g->l.path) - 1));

	if (matchpath(incomplete_generic1_path, g->l.path))
		ind = incomplete(incomplete_generic1_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	else if (matchpath(incomplete_generic2_path, g->l.path))
		ind = incomplete(incomplete_generic2_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	else
		ind = incomplete(incomplete_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	if (ind && fileexists(ind))
		return 1;
	if (matchpath(incomplete_generic1_path, g->l.path))
		ind = incomplete(incomplete_generic1_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	else if (matchpath(incomplete_generic2_path, g->l.path))
		ind = incomplete(incomplete_generic2_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	else
		ind = incomplete(incomplete_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	return (ind && fileexists(ind)) ? 1 : 0;
}

void 
remove_nfo_indicator(GLOBAL *g)
{
	int		k = 2;
	char		path[2][PATH_MAX];

	buffer_paths(g, path, &k, ((int)strlen(g->l.path)-1));

	if (matchpath(incomplete_generic1_path, g->l.path))
		g->l.nfo_incomplete = incomplete(incomplete_generic1_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	else if (matchpath(incomplete_generic2_path, g->l.path))
		g->l.nfo_incomplete = incomplete(incomplete_generic2_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	else
		g->l.nfo_incomplete = incomplete(incomplete_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	if (fileexists(g->l.nfo_incomplete))
		unlink(g->l.nfo_incomplete);
	if (matchpath(incomplete_generic1_path, g->l.path))
		g->l.nfo_incomplete = incomplete(incomplete_generic1_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	else if (matchpath(incomplete_generic2_path, g->l.path))
		g->l.nfo_incomplete = incomplete(incomplete_generic2_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	else
		g->l.nfo_incomplete = incomplete(incomplete_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
	if (fileexists(g->l.nfo_incomplete))
		unlink(g->l.nfo_incomplete);
}

void
remove_sample_indicator(GLOBAL *g)
{
        int             k = 2;
	char            path[2][PATH_MAX];

	buffer_paths(g, path, &k, ((int)strlen(g->l.path)-1));

	if (matchpath(incomplete_generic1_path, g->l.path))
		g->l.sample_incomplete = incomplete(incomplete_generic1_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	else if (matchpath(incomplete_generic2_path, g->l.path))
	        g->l.sample_incomplete = incomplete(incomplete_generic2_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	else
	        g->l.sample_incomplete = incomplete(incomplete_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	if (fileexists(g->l.sample_incomplete))
	        unlink(g->l.sample_incomplete);
	if (matchpath(incomplete_generic1_path, g->l.path))
	        g->l.sample_incomplete = incomplete(incomplete_generic1_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	else if (matchpath(incomplete_generic2_path, g->l.path))
	        g->l.sample_incomplete = incomplete(incomplete_generic2_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	else
	        g->l.sample_incomplete = incomplete(incomplete_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
	if (fileexists(g->l.sample_incomplete))
	        unlink(g->l.sample_incomplete);
}

void 
getrelname(GLOBAL *g)
{
	int		k = 2, subc;
	char		path[2][PATH_MAX];

	buffer_paths(g, path, &k, ((int)strlen(g->l.path)-1));

	subc = subcomp(path[1], g->l.basepath);

	d_log("getrelname():\tsubc:\t\t%d\n", subc);
	d_log("\t\t\tpath[0]:\t%s\n", path[0]);
	d_log("\t\t\tpath[1]:\t%s\n", path[1]);
	d_log("\t\t\tg->l.path:\t%s\n", g->l.path);

	if (subc) {
		safe_snprintf(g->v.misc.release_name, PATH_MAX, "%s/%s", path[0], path[1]);
		strlcpy(g->l.link_source, g->l.path, PATH_MAX);
		strlcpy(g->l.link_target, path[1], PATH_MAX);
		if (matchpath(incomplete_generic1_path, g->l.path)) {
			g->l.incomplete = incomplete(incomplete_generic1_cd_indicator, path, &g->v, INCOMPLETE_NORMAL);
			g->l.nfo_incomplete = incomplete(incomplete_generic1_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
			g->l.sample_incomplete = incomplete(incomplete_generic1_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
			g->l.sfv_incomplete = incomplete(incomplete_generic1_base_sfv_indicator, path, &g->v, INCOMPLETE_SFV);
		} else if (matchpath(incomplete_generic2_path, g->l.path)) {
			g->l.incomplete = incomplete(incomplete_generic2_cd_indicator, path, &g->v, INCOMPLETE_NORMAL);
			g->l.nfo_incomplete = incomplete(incomplete_generic2_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
			g->l.sample_incomplete = incomplete(incomplete_generic2_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
			g->l.sfv_incomplete = incomplete(incomplete_generic2_base_sfv_indicator, path, &g->v, INCOMPLETE_SFV);
		} else {
			g->l.incomplete = incomplete(incomplete_cd_indicator, path, &g->v, INCOMPLETE_NORMAL);
			g->l.nfo_incomplete = incomplete(incomplete_base_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
			g->l.sample_incomplete = incomplete(incomplete_base_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
			g->l.sfv_incomplete = incomplete(incomplete_base_sfv_indicator, path, &g->v, INCOMPLETE_SFV);
		}
		g->l.in_cd_dir = 1;
	} else {
		strlcpy(g->v.misc.release_name, path[1], PATH_MAX);
		strlcpy(g->l.link_source, g->l.path, PATH_MAX);
		strlcpy(g->l.link_target, path[1], PATH_MAX);
		if (matchpath(incomplete_generic1_path, g->l.path)) {
			g->l.incomplete = incomplete(incomplete_generic1_indicator, path, &g->v, INCOMPLETE_NORMAL);
			g->l.nfo_incomplete = incomplete(incomplete_generic1_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
			g->l.sample_incomplete = incomplete(incomplete_generic1_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
			g->l.sfv_incomplete = incomplete(incomplete_generic1_sfv_indicator, path, &g->v, INCOMPLETE_SFV);
		} else if (matchpath(incomplete_generic2_path, g->l.path)) {
			g->l.incomplete = incomplete(incomplete_generic2_indicator, path, &g->v, INCOMPLETE_NORMAL);
			g->l.nfo_incomplete = incomplete(incomplete_generic2_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
			g->l.sample_incomplete = incomplete(incomplete_generic2_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
			g->l.sfv_incomplete = incomplete(incomplete_generic2_sfv_indicator, path, &g->v, INCOMPLETE_SFV);
		} else {
			g->l.incomplete = incomplete(incomplete_indicator, path, &g->v, INCOMPLETE_NORMAL);
			g->l.nfo_incomplete = incomplete(incomplete_nfo_indicator, path, &g->v, INCOMPLETE_NFO);
			g->l.sample_incomplete = incomplete(incomplete_sample_indicator, path, &g->v, INCOMPLETE_SAMPLE);
			g->l.sfv_incomplete = incomplete(incomplete_sfv_indicator, path, &g->v, INCOMPLETE_SFV);
		}
		g->l.in_cd_dir = 0;
	}

	d_log("\t\t\tlink_source:\t%s\n", g->l.link_source);
	d_log("\t\t\tlink_target:\t%s\n", g->l.link_target);
	d_log("\t\t\tg->l.incomplete:\t%s\n", g->l.incomplete);
	d_log("\t\t\tg->l.nfo_incomplete:\t%s\n", g->l.nfo_incomplete);
	d_log("\t\t\tg->l.sample_incomplete:\t%s\n", g->l.sample_incomplete);
	d_log("\t\t\tg->l.sfv_incomplete:\t%s\n", g->l.sfv_incomplete);
}

unsigned char 
get_filetype(GLOBAL *g, char *ext)
{
	if (!strcasecmp(ext, "zip"))
		return 0;
	if (!strcasecmp(ext, "sfv"))
		return 1;
	if (!strcasecmp(ext, "nfo"))
		return 2;
	if (strcomp(allowed_types, ext) && !matchpath(allowed_types_exemption_dirs, g->l.path))
		return 4;
	if (!strcomp(ignored_types, ext))
		return 3;

	return 255;
}

#if ( audio_group_sort == TRUE )
char    *
remove_pattern(param, pattern, op)
	char           *param, *pattern;
	int		op;
{
	register int	len;
	register char  *end;
	register char  *p, *ret, c;

	if (param == NULL || *param == '\0')
		return (param);
	if (pattern == NULL || *pattern == '\0')	/* minor optimization */
		return (param);

	len = (int)strlen(param);
	end = param + len;

	switch (op) {
	case RP_LONG_LEFT:	/* remove longest match at start */
		for (p = end; p >= param; p--) {
			c = *p;
			*p = '\0';
			if ((fnmatch(pattern, param, 0)) != FNM_NOMATCH) {
				*p = c;
				return (p);
			}
			*p = c;
		}
		break;

	case RP_SHORT_LEFT:	/* remove shortest match at start */
		for (p = param; p <= end; p++) {
			c = *p;
			*p = '\0';
			if (fnmatch(pattern, param, 0) != FNM_NOMATCH) {
				*p = c;
				return (p);
			}
			*p = c;
		}
		break;


	case RP_LONG_RIGHT:	/* remove longest match at end */
		for (p = param; p <= end; p++) {
			if (fnmatch(pattern, param, 0) != FNM_NOMATCH) {
				c = *p;
				*p = '\0';
				ret = param;
				*p = c;
				return (ret);
			}
		}
		break;

	case RP_SHORT_RIGHT:	/* remove shortest match at end */
		for (p = end; p >= param; p--) {
			if (fnmatch(pattern, param, 0) != FNM_NOMATCH) {
				c = *p;
				*p = '\0';
				ret = param;
				*p = c;
				return (ret);
			}
		}
		break;
	}
	return (param);		/* no match, return original string */
}
#endif

void *
ng_realloc(void *mempointer, size_t memsize, int zero_it, int exit_on_error, struct VARS *raceI, int zero_pointer)
{
	if (zero_pointer)
		mempointer = malloc(memsize);
	else
		mempointer = realloc(mempointer, memsize);
	if (mempointer == NULL) {
		d_log("ng_realloc: realloc failed: %s\n", strerror(errno));
		if (exit_on_error) {
			remove_lock(raceI);
			exit(EXIT_FAILURE);
		}
	} else if (zero_it)
		bzero(mempointer, memsize);
	return mempointer;
}

void *
ng_malloc(int memsize, int zero_it, int exit_on_error)
{
	void *mempointer; 
	mempointer = malloc(memsize);

	if (mempointer == NULL) {
		d_log("ng_malloc: malloc failed: %s\n", strerror(errno));
		if (exit_on_error) {
			exit(EXIT_FAILURE);
		}
	} else if (zero_it)
		bzero(mempointer, memsize);
	return mempointer;
}


void *
ng_realloc2(void *mempointer, size_t memsize, int zero_it, int exit_on_error, int zero_pointer)
{
	if (zero_pointer)
		mempointer = malloc(memsize);
	else
		mempointer = realloc(mempointer, memsize);
	if (mempointer == NULL) {
		d_log("ng_realloc2: realloc failed: %s\n", strerror(errno));
		if (exit_on_error) {
			exit(EXIT_FAILURE);
		}
	} else if (zero_it)
		bzero(mempointer, memsize);
	return mempointer;
}

void *
ng_free(void *mempointer)
{
	if (mempointer)
		free(mempointer);
	return 0;
}

int
copyfile(char *from_name, char *to_name)
{
  FILE *from, *to;
  char ch;
  int  retvar = 0;

  if((from = fopen(from_name, "rb"))==NULL) {
    d_log("copyfile: cannot open source file.\n");
    return 1;
  }
  if((to = fopen(to_name, "wb"))==NULL) {
    d_log("copyfile: cannot open destination file.\n");
    fclose(from);
    return 1;
  }
  while(!feof(from)) {
    ch = fgetc(from);
    if(ferror(from)) {
      d_log("copyfile: error reading source file.\n");
      retvar = 1;
      break;
    }
    if(!feof(from)) fputc(ch, to);
    if(ferror(to)) {
      d_log("copyfile: error writing destination file.\n");
      retvar = 1;
      break;
    }
  }
  if(fclose(from)==EOF) {
    d_log("copyfile: error closing source file.\n");
    retvar = 1;
  }
  if(fclose(to)==EOF) {
    d_log("copyfile: error closing destination file.\n");
    retvar = 1;
  }
  return retvar;
}

int
extractDirname(char *dirname, char *absoluteDirname)
{
        char *slash = strrchr(absoluteDirname, '/');

        /* index 0 counts too: "/foo" -> "foo" */
        strcpy(dirname, slash ? slash + 1 : absoluteDirname);
        return slash ? (int)(slash - absoluteDirname) : 0;
}

int make_sfv(char *reldir) {
	static struct dirent	*dp;
	static struct stat	stat_buf;
	DIR			*dirp;
	int			fd, fcount = 0;
	static char		buf[PATH_MAX + 3];
	char			*fp;

	if (!(dirp = opendir("."))) {
		d_log("make_sfv: Failed to open current dir: %s\n", strerror(errno));
		return 1;
	}
	if ((fd = open("pzs-ng.sfv", O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW, 0666)) == -1) {
		d_log("make_sfv: Failed to create pzs-ng.sfv: %s\n", strerror(errno));
		(void)closedir(dirp);
		return 1;
	}
	while ((dp = readdir(dirp)) != NULL) {
		fp = dp->d_name + NAMLEN(dp) - 3;
		if (NAMLEN(dp) > 2 && *dp->d_name != '.' &&
		    !strcomp(ignored_types, fp) &&
		    (!strcomp(allowed_types, fp) || (strcomp(allowed_types, fp) && matchpath(allowed_types_exemption_dirs, reldir))) &&
		    strcmp(dp->d_name, "pzs-ng.sfv") &&
		    (dp->d_type == DT_REG || (!stat(dp->d_name, &stat_buf) && S_ISREG(stat_buf.st_mode) )) &&
		    strcmp(fp, "nfo")) {
			d_log("make_sfv: Adding \"%-20s 00000000\" to sfv\n", dp->d_name);
			snprintf(buf, sizeof(buf), "%-20s 00000000\n", dp->d_name);
			fcount++;
		        if ((write(fd, buf, strlen(buf))) == -1) {
		                d_log("make_sfv: write failed: %s\n", strerror(errno));
				(void)close(fd);
				(void)closedir(dirp);
				return 1;
			}
		} else
			d_log("make_sfv: Ignoring %s (check allowed_types and ignored_types if this is wrong)\n", dp->d_name);
	}
	if (!fcount) {
		d_log("make_sfv: Did not find anything to put in the sfv - removing sfv\n");
		unlink("pzs-ng.sfv");
	}
	(void)close(fd);
	(void)closedir(dirp);
	return 0;
}

unsigned int
match_lenient(DIR *dir, char *fname)
{
	unsigned int		crc = 0;
	static struct dirent   *dp;

	if (dir == NULL)
		return 0;
	rewinddir(dir);
	while ((dp = readdir(dir))) {
		if (lenient_compare(dp->d_name, fname)) {
			crc = calc_crc32(dp->d_name);
			return crc;
		}
	}
	return 0;
}
unsigned int
insampledir(char *dirname)
{
	char	*t = strrchr(dirname, '/');
	char	sample[sizeof(sample_list)+1];
	char	*p = NULL;

	if (strlen(sample_list) < 2)
		return 0;
	if (t == NULL)
		t = dirname;
	else
		t++;
	strlcpy(sample, sample_list, sizeof(sample));
	while (p != sample) {
		p = strrchr(sample, ',');
		if (p != NULL) {
			*p = '\0';
			p++;
		} else
			p = sample;
		if (!strncasecmp(t,p,strlen(p)))
			if (strlen(t) == strlen(p))
				return 1;
	}
	return 0;
}

void
createstatusbar(const char *bar)
{
    if (bar == NULL)
        return;
#if ( status_bar_type == BAR_OFF )
    (void)bar;
#else
    char *newbar, *tmp;
    tmp = newbar = malloc(strlen(bar) + 1);
    strcpy(newbar, bar);

    tmp = strtok(newbar, "\n");
    while (tmp != NULL)
    {
/* Creates status bar file */
#if ( status_bar_type == BAR_FILE )
        createzerofile(tmp);
#endif
#if ( status_bar_type == BAR_DIR )
        mkdir(tmp, 0777);
#endif

        tmp = strtok(NULL, "\n");
    }
    free(newbar);
#endif
}


/* chmods each file in a newline-separated list. */
int
chmod_each(const char *list, mode_t mode)
{
    int fail = 0;
    char *newlist, *item;
    item = newlist = malloc(strlen(list) + 1);
    strcpy(newlist, list);

    item = strtok(newlist, "\n");
    while (item != NULL)
    {
        if (chmod(item, mode) != 0)
            fail = -1;
        item = strtok(NULL, "\n");
    }
    free(newlist);

    return fail;
}

struct banned_entry {
	char	*pat;
	size_t	len;
	int	is_glob;
};

static struct banned_entry	*banned_cache = NULL;
static size_t			 banned_cache_len = 0;
static size_t			 banned_cache_cap = 0;
static int			 banned_cache_loaded = 0;
static int			 banned_cache_atexit = 0;
static dev_t			 banned_cache_dev = 0;
static ino_t			 banned_cache_ino = 0;
static off_t			 banned_cache_size = 0;
static time_t			 banned_cache_mtime = 0;

static void
free_banned_cache(void)
{
	size_t i;

	for (i = 0; i < banned_cache_len; i++)
		free(banned_cache[i].pat);
	free(banned_cache);
	banned_cache = NULL;
	banned_cache_len = 0;
	banned_cache_cap = 0;
	banned_cache_loaded = 0;
}

static int
load_banned_cache(void)
{
	int		fd;
	struct stat	st;
	FILE		*fp;
	char		buf[500];

	if (stat(banned_filelist, &st) == -1) {
		d_log("filebanned_match: failed to stat banned_filelist (%s): %s\n", banned_filelist, strerror(errno));
		free_banned_cache();
		return 0;
	}
	if (banned_cache_loaded &&
	    st.st_dev == banned_cache_dev && st.st_ino == banned_cache_ino &&
	    st.st_size == banned_cache_size && st.st_mtime == banned_cache_mtime)
		return 1;

	free_banned_cache();
	if ((fd = open(banned_filelist, O_RDONLY)) == -1) {
		d_log("filebanned_match: failed to open banned_filelist - open(%s): %s\n", banned_filelist, strerror(errno));
		return 0;
	}
	if ((fp = fdopen(fd, "r")) == NULL) {
		d_log("filebanned_match: failed to open banned_filelist - fdopen(%s): %s\n", banned_filelist, strerror(errno));
		close(fd);
		return 0;
	}
	if (!banned_cache_atexit) {
		atexit(free_banned_cache);
		banned_cache_atexit = 1;
	}
	while (fgets(buf, sizeof(buf), fp)) {
		size_t plen;
		char *copy;

		buf[strcspn(buf, "\r\n")] = '\0';
		if (*buf == '\0' || *buf == ' ' || *buf == '\t' || *buf == '#')
			continue;
		strtolower(buf);
		plen = strlen(buf);
		if (banned_cache_len == banned_cache_cap) {
			size_t ncap = banned_cache_cap ? banned_cache_cap * 2 : 128;
			struct banned_entry *ne = realloc(banned_cache, ncap * sizeof(*ne));
			if (!ne) {
				fclose(fp);
				free_banned_cache();
				return 0;
			}
			banned_cache = ne;
			banned_cache_cap = ncap;
		}
		copy = strdup(buf);
		if (!copy) {
			fclose(fp);
			free_banned_cache();
			return 0;
		}
		banned_cache[banned_cache_len].pat = copy;
		banned_cache[banned_cache_len].len = plen;
		banned_cache[banned_cache_len].is_glob = (strpbrk(copy, "*?[\\") != NULL);
		banned_cache_len++;
	}
	fclose(fp);
	banned_cache_dev = st.st_dev;
	banned_cache_ino = st.st_ino;
	banned_cache_size = st.st_size;
	banned_cache_mtime = st.st_mtime;
	banned_cache_loaded = 1;
	return 1;
}

int
filebanned_match(const char *filename)
{
	size_t	flen = strlen(filename), i;
	char	*fbuf;
	int	matched = 0;

	if (!load_banned_cache())
		return 0;
	fbuf = malloc(flen + 1);
	if (!fbuf)
		return 0;
	memcpy(fbuf, filename, flen + 1);
	strtolower(fbuf);

	for (i = 0; i < banned_cache_len; i++) {
		if (!banned_cache[i].is_glob) {
			if (flen == banned_cache[i].len && memcmp(fbuf, banned_cache[i].pat, flen) == 0) {
				d_log("filebanned_match: found match: %s\n", fbuf);
				matched = 1;
				break;
			}
		} else if (!fnmatch(banned_cache[i].pat, fbuf, 0)) {
			d_log("filebanned_match: found match: %s\n", fbuf);
			matched = 1;
			break;
		}
	}
	free(fbuf);
	return matched;
}


/* kSa - yes this is somewhat inefficient as we'll open the banned file every time and it's not cached
   i'm not going to rewrite the code here and rely on fs caching. also, someone should rewrite zipscript in a
   memor-safe language - sigh
*/
int
_err_file_banned(const char *fn, struct VARS *v) {
	if (0 != filebanned_match(fn)) {
		d_log("%s: seems like someone is trying to mess with you (%s):\n", __FILE__, fn);
		unlink(fn);
		if (NULL != v) {
			remove_lock(v);
		}
		exit(EXIT_FAILURE);
	}
	return 0;
}


/*
 * Append a formatted string at p without writing past end, the last usable
 * byte (kept for the terminating NUL). Returns how far p may advance, so
 * `p += bappend(p, end, ...)` stops at end and truncates instead of
 * overflowing.
 */
int
bappend(char *p, const char *end, const char *format, ...)
{
	va_list		args;
	int		n;

	if (p >= end)
		return 0;
	va_start(args, format);
	n = vsnprintf(p, end - p + 1, format, args);
	va_end(args);
	if (n < 0)
		return 0;
	return n > end - p ? (int)(end - p) : n;
}

void
safe_snprintf(char *buffer, size_t size, const char *format, ...) {
    va_list args, args_copy;
    va_start(args, format);
    va_copy(args_copy, args);
    int result = vsnprintf(buffer, size, format, args);
    char *first_arg = va_arg(args_copy, char*);

    va_end(args);
	va_end(args_copy);

    // Check for truncation
    if (result < 0 || (size_t)result >= size) {
		d_log("resulting file path too long : %s (format %s) (max length %d)", first_arg, format, size);
		exit(EXIT_FAILURE);
    }
}


bool is_process_running(pid_t pid) {
    if (pid <= 0) 
	    return false;

	if (kill(pid, 0) == 0 || errno == EPERM) {
	    d_log_ext("is_process_running", "Process pid=%d is still running.\n", pid);
        return true;
	}

    return false;  // ESRCH
}

time_t get_earliest_file_time(const char *directory_path) {
    time_t earliest_file_time = 0;
    struct dirent *entry;
    DIR *dp = opendir(directory_path);
    struct stat file_stat;

    if (dp != NULL) {
        while ((entry = readdir(dp))) {
            // Skip "." and ".."
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                continue;

            char filepath[PATH_MAX];
            snprintf(filepath, PATH_MAX, "%s/%s", directory_path, entry->d_name);

			// Get file info
            if (stat(filepath, &file_stat) == 0) {
                // Only consider regular files
                if (S_ISREG(file_stat.st_mode)) {
                    if (earliest_file_time == 0 || file_stat.st_mtime < earliest_file_time)
                        earliest_file_time = file_stat.st_mtime;
                }
            }
        }
        closedir(dp);
    }

    // If no files found, use directory's modification time
    if (earliest_file_time == 0) {
        if (stat(directory_path, &file_stat) == 0) {
            earliest_file_time = file_stat.st_mtime;
        }
    }

    return earliest_file_time;
}
