/* Regression harness for check_zipfile() and extract_diz() symlink handling.
 * Verifies:
 *   1. Symlinks named file_id.diz or *.nfo inside an extracted zip dir are never
 *      moved into the release dir or chmod'd (target permissions stay untouched).
 *   2. Regular FILE_ID.DIZ and *.NFO files are still extracted and lowercased.
 *   3. extract_diz() unlinks and rejects a non-regular file_id.diz produced by unzip.
 * Prints RESULT:PASS or RESULT:FAIL. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "zsfunctions.h"
#include "race-file.h"

static int check(int cond, const char *what)
{
	printf("RESULT:%s %s\n", cond ? "PASS" : "FAIL", what);
	return cond ? 0 : 1;
}

static int write_reg(const char *path, const char *data, mode_t mode)
{
	int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, mode);
	if (fd == -1)
		return -1;
	if (write(fd, data, strlen(data)) != (ssize_t)strlen(data)) {
		close(fd);
		return -1;
	}
	if (fchmod(fd, mode) == -1) {
		close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

int main(void)
{
	struct stat st;

	umask(0);
	if (write_reg("victim.txt", "secret\n", 0600) != 0)
		return check(0, "create victim file");

	/* 1. Symlinks inside .unzipped must not be moved or chmod'd */
	if (mkdir(".unzipped", 0755) != 0)
		return check(0, "mkdir .unzipped (case 1)");
	if (symlink("../victim.txt", ".unzipped/file_id.diz") != 0 ||
	    symlink("../victim.txt", ".unzipped/evil.nfo") != 0 ||
	    symlink("/nonexistent/target", ".unzipped/dangling.nfo") != 0)
		return check(0, "create symlinks in .unzipped");

	check_zipfile(".unzipped", "dummy.zip", 0);

	if (lstat("file_id.diz", &st) == 0 || errno != ENOENT)
		return check(0, "symlink file_id.diz not moved into release dir");
	if (lstat("evil.nfo", &st) == 0 || errno != ENOENT)
		return check(0, "symlink evil.nfo not moved into release dir");
	if (lstat("dangling.nfo", &st) == 0 || errno != ENOENT)
		return check(0, "dangling symlink nfo not moved into release dir");
	if (stat("victim.txt", &st) != 0 || (st.st_mode & 0777) != 0600)
		return check(0, "symlink target permissions stayed 0600");
	if (lstat(".unzipped", &st) == 0 || errno != ENOENT)
		return check(0, ".unzipped cleaned up after symlink case");

	/* 2. Regular files are still extracted while sibling symlinks are skipped */
	if (mkdir(".unzipped", 0755) != 0)
		return check(0, "mkdir .unzipped (case 2)");
	if (write_reg(".unzipped/FILE_ID.DIZ", "[01/02]\n", 0600) != 0 ||
	    write_reg(".unzipped/Release.NFO", "nfo body\n", 0600) != 0 ||
	    symlink("../victim.txt", ".unzipped/link.nfo") != 0)
		return check(0, "populate .unzipped (case 2)");

	check_zipfile(".unzipped", "dummy.zip", 0);

	if (lstat("file_id.diz", &st) != 0 || !S_ISREG(st.st_mode) || (st.st_mode & 0777) != 0644)
		return check(0, "regular FILE_ID.DIZ extracted as 0644 regular file");
	if (lstat("release.nfo", &st) != 0 || !S_ISREG(st.st_mode) || (st.st_mode & 0777) != 0644)
		return check(0, "regular Release.NFO extracted as 0644 regular file");
	if (lstat("link.nfo", &st) == 0 || errno != ENOENT)
		return check(0, "sibling symlink link.nfo not moved");
	if (stat("victim.txt", &st) != 0 || (st.st_mode & 0777) != 0600)
		return check(0, "victim permissions still 0600 after regular extraction");
	unlink("file_id.diz");
	unlink("release.nfo");

	/* 3. extract_diz() rejects and unlinks a symlink created by unzip */
	if (extract_diz("dummy.zip") == 0)
		return check(0, "extract_diz() rejected symlink file_id.diz");
	if (lstat("file_id.diz", &st) == 0 || errno != ENOENT)
		return check(0, "extract_diz() unlinked symlink file_id.diz");
	if (stat("victim.txt", &st) != 0 || (st.st_mode & 0777) != 0600)
		return check(0, "victim permissions untouched after extract_diz()");

	return check(1, "check_zipfile() and extract_diz() reject symlinks and keep regular extraction");
}
