/*
 * Marks a directory as deleted in dirlog
 * @version 20110921
 * @author Sked
 */

#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <inttypes.h>
#include <errno.h>
#include "../conf/zsconfig.h"
#include "../include/zsconfig.defaults.h"

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifndef HAVE_STRLCPY
# include "strl/strl.h"
#endif

/* configure sets GLVERSION only for glftpd builds; others take the generic layout */
#ifndef GLVERSION
#define GLVERSION 0
#endif

/* Force structure alignment to 4 bytes (for 64bit support). */
#if ( GLVERSION != 20164 )
#pragma pack(push, 4)
#endif

/* 32-bit time values (for 64bit support). */
typedef int32_t time32_t;

#if ( GLVERSION == 13232 )
struct dirlog {
    uint16_t    status;          /* 0 = NEWDIR, 1 = NUKE, 2 = UNNUKE, 3 = DELETED */
    time32_t    uptime;          /* Creation time since epoch (man 2 time) */
    uint16_t    uploader;        /* The userid of the creator */
    uint16_t    group;           /* The groupid of the primary group of the creator */
    uint16_t    files;           /* The number of files inside the dir */
    int32_t     bytes;           /* The number of bytes in the dir */
    char        dirname[255];    /* The name of the dir (fullpath) */
    char        dummy[8];        /* Unused, kept for compatibility reasons */
} __attribute__((deprecated));
#elif ( GLVERSION == 20164 )
struct dirlog {
    ushort      status;          /* 0 = NEWDIR, 1 = NUKE, 2 = UNNUKE, 3 = DELETED */
    time_t      uptime;          /* Creation time since epoch (man 2 time) */
    ushort      uploader;        /* The userid of the creator */
    ushort      group;           /* The groupid of the primary group of the creator */
    ushort      files;           /* The number of files inside the dir */
    unsigned long long bytes;    /* The number of bytes in the dir */
    char        dirname[255];    /* The name of the dir (fullpath) */
    struct dirlog *nxt;          /* Unused, kept for compatibility reasons */
    struct dirlog *prv;          /* Unused, kept for compatibility reasons */
};
#else
/* 20132 & 20032 & 20232 & 20264 */
struct dirlog {
    uint16_t    status;          /* 0 = NEWDIR, 1 = NUKE, 2 = UNNUKE, 3 = DELETED */
    time32_t    uptime;          /* Creation time since epoch (man 2 time) */
    uint16_t    uploader;        /* The userid of the creator */
    uint16_t    group;           /* The groupid of the primary group of the creator */
    uint16_t    files;           /* The number of files inside the dir */
    uint64_t    bytes;           /* The number of bytes in the dir */
    char        dirname[255];    /* The name of the dir (fullpath) */
    char        dummy[8];        /* Unused, kept for compatibility reasons */
};
#endif

/* Restore default structure alignment for non-critical structures. */
#if ( GLVERSION != 20164 )
#pragma pack(pop)
#endif

static int
lock_db(int fd)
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

static FILE *
open_locked_db(const char *path)
{
	FILE *fp;
	struct stat fdst, pathst;
	int tries;

	for (tries = 0; tries < 64; tries++) {
		if (!(fp = fopen(path, "r+b")))
			return NULL;
		if (lock_db(fileno(fp)) == -1) {
			fclose(fp);
			return NULL;
		}
		if (fstat(fileno(fp), &fdst) == 0 && stat(path, &pathst) == 0 &&
		    fdst.st_dev == pathst.st_dev && fdst.st_ino == pathst.st_ino)
			return fp;
		/* Replaced while we waited for the lock; reopen the current inode. */
		fclose(fp);
	}
	errno = EAGAIN;
	return NULL;
}

int 
main(int argc, char *argv[])
{
	FILE *fp, *fp2;
	char rlsname[1024], data2[1024], dirlog[1024];
	struct dirlog buffer;
	int io_err = 0, saved_errno = 0;

	if (argc != 2) {
		printf("Please give a directory to undupe as well\n");
		return 1;
	}

	strlcpy(dirlog, dirlogpath, sizeof(dirlog));
	strlcpy(rlsname, argv[1], sizeof(rlsname));
	/* Unpredictable, exclusively-created temp file in the same directory, so a
	 * local user cannot pre-plant a symlink at a guessable path and have this
	 * setuid-root helper follow it (fopen "w+b" followed a planted symlink). */
	if ((size_t)snprintf(data2, sizeof(data2), "%s/dirlog.XXXXXX", storage) >= sizeof(data2)) {
		printf("FATAL ERROR: Tempfile path too long\n");
		return 1;
	}

	if (!(fp = open_locked_db(dirlog))) {
		printf("FATAL ERROR: Unable to open/lock dirlog (%s): %s\n", dirlog, strerror(errno));
		return 1;
	}
	{
		int tfd = mkstemp(data2);
		struct stat tst;
		if (tfd < 0 || fstat(tfd, &tst) != 0 ||
		    !S_ISREG(tst.st_mode) || tst.st_nlink != 1) {
			printf("FATAL ERROR: Unable to create tempfile (%s)\n", data2);
			if (tfd >= 0) { unlink(data2); close(tfd); }
			fclose(fp);
			return 1;
		}
		/* keep the mode the daemon's readers expect (mkstemp creates 0600) */
		if (fchmod(tfd, 0666))
			printf("WARNING: Failed to chmod tempfile %s: %s\n", data2, strerror(errno));
		if (!(fp2 = fdopen(tfd, "w+b"))) {
			printf("FATAL ERROR: Unable to write to tempfile (%s)\n", data2);
			unlink(data2); close(tfd); fclose(fp);
			return 1;
		}
	}

	while (fread(&buffer, sizeof(struct dirlog), 1, fp) == 1) {
		/* If we find the rlsname, mark it deleted */
		if (strcmp(buffer.dirname, rlsname) == 0)
			buffer.status = 3;
		if (fwrite(&buffer, sizeof(struct dirlog), 1, fp2) != 1) {
			io_err = 1;
			saved_errno = errno;
			break;
		}
	}
	if (!io_err && ferror(fp)) {
		io_err = 1;
		saved_errno = errno;
	}
	if (fflush(fp2) != 0 && !io_err) {
		io_err = 1;
		saved_errno = errno;
	}
	if (fclose(fp2) != 0 && !io_err) {
		io_err = 1;
		saved_errno = errno;
	}

	if (io_err) {
		printf("FATAL ERROR: Failed while rewriting dirlog (%s): %s\n", dirlog, strerror(saved_errno));
		unlink(data2);
		fclose(fp);
		return 1;
	}

	/*
	 * Time to put back the remainder of the dirlog while still holding
	 * the lock on fp. We try renaming the tempfile first; if this fails
	 * (e.g. EXDEV or non-writable dir) we stream into the locked original.
	 */
	if (rename(data2, dirlog) == -1) {
		FILE *src;
		off_t written = 0;

		if (!(src = fopen(data2, "rb"))) {
			printf("FATAL ERROR: Unable to open tempfile (%s)\n", data2);
			unlink(data2);
			fclose(fp);
			return 1;
		}

		rewind(fp);
		clearerr(fp);
		while (fread(&buffer, sizeof(struct dirlog), 1, src) == 1) {
			if (fwrite(&buffer, sizeof(struct dirlog), 1, fp) != 1) {
				io_err = 1;
				saved_errno = errno;
				break;
			}
			written += (off_t)sizeof(struct dirlog);
		}
		if (!io_err && ferror(src)) {
			io_err = 1;
			saved_errno = errno;
		}
		if (fflush(fp) != 0 && !io_err) {
			io_err = 1;
			saved_errno = errno;
		}
		if (!io_err && ftruncate(fileno(fp), written) == -1) {
			io_err = 1;
			saved_errno = errno;
		}
		fclose(src);

		if (io_err) {
			printf("FATAL ERROR: Failed while streaming dirlog (%s): %s\n", dirlog, strerror(saved_errno));
			unlink(data2);
			fclose(fp);
			return 1;
		}

		if (fchmod(fileno(fp), 0666))
			printf("WARNING: Failed to chmod %s: %s\n", dirlog, strerror(errno));

		if (unlink(data2) != 0) {
			printf("FATAL ERROR: Unable to delete tempfile (%s)\n", data2);
			fclose(fp);
			return 1;
		}
	}

	if (fclose(fp) != 0) {
		printf("FATAL ERROR: Unable to close dirlog (%s): %s\n", dirlog, strerror(errno));
		return 1;
	}

	return 0;
}
