/* ADD MORE ERROR CHECKING IN THIE FILE */

#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <errno.h>

#include "objects.h"
#include "macros.h"
#include "../conf/zsconfig.h"
#include "../include/zsconfig.defaults.h"

#ifndef PATH_MAX
 #define _LIMITS_H_
 #ifdef _SunOS_
  #include <syslimits.h>
 #else
  #include <sys/syslimits.h>
 #endif
#endif

#ifdef _SunOS_
#include "scandir.h"
#endif

#include "datacleaner.h"

static int
has_parent_component(const char *path)
{
	const char	*p = path;

	while (*p) {
		while (*p == '/')
			p++;
		if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == '\0'))
			return 1;
		while (*p && *p != '/')
			p++;
	}
	return 0;
}

static int
site_dir_gone(const char *path)
{
	struct stat sb;

	if (stat(path, &sb) == 0)
		return !S_ISDIR(sb.st_mode);
	return (errno == ENOENT || errno == ENOTDIR);
}

int 
main(int argc, char **argv)
{
	int		zd_length;
	char		st[PATH_MAX];
	char		*wd;

	zd_length = (int)strlen(storage);

	if (argc == 1) {
		check_dir_loop(storage, zd_length);
	} else {
		if ((zd_length + 1 + (int)strlen(argv[1])) < PATH_MAX) {
			if ( !strncmp(argv[1], "RMD ", 4) && has_parent_component(argv[1] + 4)) {
				fprintf(stderr, "Unsafe path: %s\n", argv[1] + 4);
				return 2;
			}
			if ( strncmp(argv[1], "RMD ", 4) && !strncmp(argv[1], "/", 1) && has_parent_component(argv[1])) {
				fprintf(stderr, "Unsafe path: %s\n", argv[1]);
				return 2;
			}
			if ( !strncmp(argv[1], "RMD ", 4)) {
				/* script is called as a cscript for RMD */
				if (!strncmp(argv[1] + 4, "/", 1)) {
					/* client uses full path to dir */
					if (snprintf(st, sizeof(st), storage "/%s/%s", sitepath_dir, argv[1] + 4) >= (int)sizeof(st)) {
						fprintf(stderr, "Unsafe path: %s\n", argv[1] + 4);
						return 2;
					}
				} else {
					/* client give only name of dir - the guard above
					 * only sized storage+argv[1], not the getcwd()
					 * component spliced in here, so bound it now */
					if (( wd = getcwd(NULL, PATH_MAX)) == NULL) {
						exit (2);
					} else {
						int need = snprintf(st, sizeof(st), storage "/%s/%s", wd, argv[1] + 4);
						free(wd);
						if (need >= (int)sizeof(st)) {
							fprintf(stderr, "Unsafe path: %s\n", argv[1] + 4);
							return 2;
						}
					}
				}
			} else if ( !strncmp(argv[1], "/", 1)) {
				/* script is called with an argument from (chroot) shell */
				if (snprintf(st, sizeof(st), storage "/%s", argv[1]) >= (int)sizeof(st)) {
					fprintf(stderr, "Unsafe path: %s\n", argv[1]);
					return 2;
				}
				printf("Checking dir: %s\n", st);
			} else {
				/* script is called with bad args - scanning current dirs */
				if (( wd = getcwd(NULL, PATH_MAX)) == NULL) {
						exit (2);
				} else {
					int need = snprintf(st, sizeof(st), storage "/%s", wd);
					free(wd);
					if (need >= (int)sizeof(st)) {
						fprintf(stderr, "Unsafe path: cwd too long\n");
						return 2;
					}
				}
			}
		} else {
			return 2;
		}
		/* if the target dir is already gone (common in RMD mode), remove directly */
		if (site_dir_gone(st + zd_length)) {
			struct stat sb;
			if (stat(st, &sb) == 0 && S_ISDIR(sb.st_mode)) {
				remove_dir_loop(st);
				rmdir(st);
			}
		} else {
			check_dir_loop(st, zd_length);
		}
	}
	return 0;
}

void 
remove_dir_loop(char *path)
{
	DIR 		*dir;
	struct dirent	*dp;
	char		target[PATH_MAX];
	struct stat	sb;

	if ((chdir(path)) == -1) {
		perror(path);
		exit(EXIT_FAILURE);
	}
	
	if ((dir = opendir(".")) == NULL) {
		perror(path);
		exit(EXIT_FAILURE);
	}
	while ((dp = readdir(dir))) {
		int is_dir;
		if (dp->d_name[0] == '.' && (dp->d_name[1] == '\0' || (dp->d_name[1] == '.' && dp->d_name[2] == '\0')))
			continue;
#ifdef _DIRENT_HAVE_D_TYPE
		if (dp->d_type == DT_DIR) {
			is_dir = 1;
		} else if (dp->d_type != DT_UNKNOWN) {
			is_dir = 0;
		} else
#endif
		{
			if (lstat(dp->d_name, &sb) == -1)
				continue;
			is_dir = S_ISDIR(sb.st_mode);
		}
		if (is_dir) {
			if (snprintf(target, sizeof(target), "%s/%s", path, dp->d_name) >= (int)sizeof(target))
				continue;
			remove_dir_loop(target);
			rmdir(target);
			if (chdir(path) == -1) {
				/* unlink() below is relative: never run it elsewhere */
				perror(path);
				exit(EXIT_FAILURE);
			}
		} else {
			unlink(dp->d_name);
		}
	}
	closedir(dir);
}

void 
check_dir_loop(char *path, int zd_length)
{
	DIR 		*dir1;
	struct dirent	*dp;
	char		target    [PATH_MAX];
	struct stat	sb;

	if (chdir(path) == -1) {
		perror(path);
		exit(EXIT_FAILURE);
	}

	if ((dir1 = opendir(".")) == NULL) {
		perror(path);
		exit(EXIT_FAILURE);
	}
	while ((dp = readdir(dir1))) {
		int is_dir;
		if (dp->d_name[0] == '.')
			continue;
#ifdef _DIRENT_HAVE_D_TYPE
		if (dp->d_type == DT_DIR) {
			is_dir = 1;
		} else if (dp->d_type != DT_UNKNOWN) {
			continue;
		} else
#endif
		{
			if (lstat(dp->d_name, &sb) == -1)
				continue;
			is_dir = S_ISDIR(sb.st_mode);
		}
		if (is_dir) {
			if (snprintf(target, sizeof(target), "%s/%s", path, dp->d_name) >= (int)sizeof(target))
				continue;
			if (!site_dir_gone(target + zd_length)) {
				check_dir_loop(target, zd_length);
				if (chdir(path) == -1) {
					perror(path);
					exit(EXIT_FAILURE);
				}
			} else {
				remove_dir_loop(target);
				rmdir(target);
				if (chdir(path) == -1) {
					perror(path);
					exit(EXIT_FAILURE);
				}
			}
		}
	}
	closedir(dir1);
}
