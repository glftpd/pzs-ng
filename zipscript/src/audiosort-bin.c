#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

#include "../conf/zsconfig.h"
#include "zsfunctions.h"
#include "audiosort.h"

int main(int argc, char *argv[])
{
	char targetDir[PATH_MAX];
	char cwdDir[PATH_MAX];
	const char *pwd = getenv("PWD");

#if ( program_uid > 0 )
	/* Not fatal: audiosort is not setuid, so this fails for non-root users */
	if (setegid(program_gid) == -1)
		d_log("audioSort: failed to change gid: %s\n", strerror(errno));
	if (seteuid(program_uid) == -1)
		d_log("audioSort: failed to change uid: %s\n", strerror(errno));
#endif

	umask(0666 & 000);

	if (argc > 1 && argv[1][0] != '\0')
	{
		size_t arglen = strlen(argv[1]);
		while (arglen > 1 && argv[1][arglen - 1] == '/')
			argv[1][--arglen] = '\0';

		if (*argv[1] == '/')
		{
			if (snprintf(targetDir, PATH_MAX, "%s", argv[1]) >= PATH_MAX) {
				d_log("audioSort: target path too long.\n");
				return 1;
			}
			d_log("audioSort: using argv[1].\n");
		}
		else
		{
			cwdDir[0] = '\0';
			if (!getcwd(cwdDir, PATH_MAX)) {
				d_log("audioSort: Failed to getcwd: %s\n", strerror(errno));
			}
#if (debug_announce)
			printf("debug info: argv[1] = '%s'\n", argv[1]);
			printf("debug info: PWD = '%s'\n", pwd ? pwd : "(null)");
			printf("debug info: getcwd() = '%s'\n", cwdDir);
#else
			d_log("audioSort-bin: argv[1] = '%s'\n", argv[1]);
			d_log("audioSort-bin: PWD = '%s'\n", pwd ? pwd : "(null)");
			d_log("audioSort-bin: getcwd() = '%s'\n", cwdDir);
#endif
			if (pwd != NULL) {
				if (snprintf(targetDir, PATH_MAX, "%s/%s", pwd, argv[1]) >= PATH_MAX) {
					d_log("audioSort: target path too long.\n");
					return 1;
				}
				d_log("audioSort: using PWD + argv[1].\n");
			} else {
				d_log("audioSort: using getcwd() + argv[1].\n");
				if (getcwd(cwdDir, PATH_MAX) == NULL) {
					d_log("audioSort: could not get current working dir: %s\n", strerror(errno));
					printf("Something bad happened when trying to decide what dir to resort.\n");
					return 1;
				}
				safe_snprintf(targetDir, PATH_MAX, "%s/%s", cwdDir, argv[1]);
			}
		}
	}
	else
	{
		if (pwd != NULL)
		{
			if (snprintf(targetDir, PATH_MAX, "%s", pwd) >= PATH_MAX) {
				d_log("audioSort: target path too long.\n");
				return 1;
			}
			d_log("audioSort: using PWD.\n");
		}
		else
		{
			d_log("audioSort: using getcwd().\n");
			if (getcwd(targetDir, PATH_MAX) == NULL)
			{
				d_log("audioSort: could not get current working dir: %s\n", strerror(errno));
				printf("Something bad happened when trying to decide what dir to resort.\n");
				return 1;
			}
		}
	}
	
	d_log("audioSort: resorting dir %s.\n", targetDir);

	printf("Resorting %s. :-)\n", targetDir);
	audioSortDir(targetDir);
	printf("Done!\n");

	return 0;
}

