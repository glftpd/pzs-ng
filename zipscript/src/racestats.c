#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/stat.h>

#include "zsfunctions.h"
#include "race-file.h"
#include "objects.h"
#include "macros.h"
#include "convert.h"
#include "dizreader.h"
#include "stats.h"

#include "../conf/zsconfig.h"
#include "../include/zsconfig.defaults.h"


static int valid_rel_path(const char *p)
{
	const char *s;

	if (!p || *p == '/' || strlen(p) >= PATH_MAX)
		return 0;
	if (strstr(p, ".."))
		return 0;
	for (s = p; *s; ) {
		if (*s == '/') {
			s++;
			if (s[0] == '.' && s[1] == '/')
				return 0;
		} else {
			s++;
		}
	}
	return 1;
}

int 
main(int argc, char **argv)
{
	GLOBAL		g;

	if (argc == 1) {
		printf("Usage: %s <path>\n", argv[0]);
		exit(EXIT_SUCCESS);
	}

	memset(&g, 0, sizeof(g));
	g.l.race = malloc(PATH_MAX);
	g.l.sfv = malloc(PATH_MAX);

	g.ui = malloc(sizeof(struct USERINFO *) * ng_max_racers);
	memset(g.ui, 0, sizeof(struct USERINFO *) * ng_max_racers);
	g.gi = malloc(sizeof(struct GROUPINFO *) * ng_max_racers);
	memset(g.gi, 0, sizeof(struct GROUPINFO *) * ng_max_racers);

	g.v.misc.slowest_user[0] = ULONG_MAX;
	g.v.misc.fastest_user[0] =
		g.v.total.speed =
		g.v.total.files_missing =
		g.v.total.files =
		g.v.total.size =
		g.v.total.users =
		g.v.total.groups = 0;

	g.v.file.name[0] = '.';
	g.v.file.name[1] = 0;

	if (!valid_rel_path(argv[1])) {
		printf("%s: invalid path argument: %s\n", argv[0], argv[1]);
		goto END;
	}
	if (chdir(argv[1]))
		goto END;
	if (!getcwd(g.l.path, PATH_MAX))
		goto END;

	getrelname(&g);

	if (snprintf(g.l.race, PATH_MAX, storage "/%s/racedata", g.l.path) >= PATH_MAX) {
		printf("%s: invalid path argument: %s\n", argv[0], argv[1]);
		goto END;
	}
	if (!fileexists(g.l.race))
		goto END;

	readrace(g.l.race, &g.v, g.ui, g.gi);

	// Verify start_time
	if (g.v.total.start_time.tv_sec == 0) {
		// Get earliest file time if start_time is zero
		time_t earliest_file_time = get_earliest_file_time(g.l.path);
		if (earliest_file_time != 0) {
			g.v.total.start_time.tv_sec = earliest_file_time;
			g.v.total.start_time.tv_usec = 0;
		} else {
			// Fallback to stop_time
			g.v.total.start_time = g.v.total.stop_time;
		}
	}

	if (snprintf(g.l.sfv, PATH_MAX, storage "/%s/sfvdata", g.l.path) >= PATH_MAX) {
		printf("%s: invalid path argument: %s\n", argv[0], argv[1]);
		goto END;
	}

	if (!fileexists(g.l.sfv)) {
		int diz_files = read_diz();
		if (diz_files > 0) {
			g.v.total.files = diz_files;
			g.v.total.files_missing += g.v.total.files;
		} else {
			g.v.total.files -= g.v.total.files_missing;
			g.v.total.files_missing = 0;
		}
	} else {
		readsfv(g.l.sfv, &g.v, 0);
	}

	sortstats(&g.v, g.ui, g.gi);
	if (!g.v.total.users)
		goto END;

	printf("%s\n", convert(&g.v, g.ui, g.gi, stats_line));

END:
	free(g.l.race);
	free(g.l.sfv);
	updatestats_free(&g);

	exit(EXIT_SUCCESS);
}
