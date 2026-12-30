#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <limits.h>

#include "race-file.h"

int main(int argc, char **argv)
{
	HEADDATA sd;
	FILE *f;
	
	if (argc != 2) {
		fprintf(stderr, "Usage: %s <file>\n", argv[0]);
		return EXIT_FAILURE;
	}
	
	if (!(f = fopen(argv[1], "r"))) {
		perror("fopen");
		return EXIT_FAILURE;
	}

	
	if (fread(&sd, sizeof(HEADDATA), 1, f) != 1) {
		fprintf(stderr, "Failed to read HEADDATA from %s\n", argv[1]);
		fclose(f);
		return EXIT_FAILURE;
	}
	printf("data version  : %u\n", sd.data_version);
	printf("release type  : %u\n", sd.data_type);
	printf("locked        : %u\n", sd.data_in_use);
	printf("data inc.     : %u\n", sd.data_incrementor);
	printf("queue         : %u/%u\n", sd.data_qcurrent, sd.data_queue);
	printf("process pid   : %u\n", sd.data_pid);
	printf("completed flag: %u\n", sd.data_completed);

	fclose(f);

	return EXIT_SUCCESS;
}
