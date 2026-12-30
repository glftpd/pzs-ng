/* Unit regressions for dizreader.c: missing file_id.diz, CRLF handling,
 * CP437 high bytes, "of" in titles, disk prefixes, and whitespace shrinking. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "dizreader.h"

static int check(int ok, const char *msg)
{
	printf("RESULT:%s %s\n", ok ? "PASS" : "FAIL", msg);
	return ok ? 0 : 1;
}

static void write_diz(const void *buf, size_t n)
{
	FILE *fp = fopen("file_id.diz", "wb");
	fwrite(buf, 1, n, fp);
	fclose(fp);
}

int main(void)
{
	int fails = 0;

	/* 1. Missing file_id.diz must return 0 cleanly (without read(-1)/close(-1)) */
	unlink("file_id.diz");
	fails += check(read_diz() == 0, "missing file_id.diz returns 0");

	/* 2. CRLF line endings collapse cleanly so trailing-space patterns match */
	{
		const char *crlf_diz = "Some Release\r\n 1/5\r\n";
		write_diz(crlf_diz, strlen(crlf_diz));
		fails += check(read_diz() == 5, "CRLF file_id.diz matches ' !/# ' pattern");
	}

	/* 3. CP437 high bytes (0x80..0xFF) around disk count (no signed-char UB) */
	{
		const unsigned char cp437_diz[] = {
			0xC9, 0xCD, 0xCD, 0xBB, '\r', '\n',
			0xBA, ' ', '[', '0', '1', '/', '1', '2', ']', ' ', 0xBA, '\r', '\n',
			0xC8, 0xCD, 0xCD, 0xBC, '\r', '\n'
		};
		write_diz(cp437_diz, sizeof(cp437_diz));
		fails += check(read_diz() == 12, "CP437 high-byte box art parses [01/12]");
	}

	/* 4. "of <number>" in a title is not a disk count; disk prefixes still parse */
	{
		const char *p1 = "The Best of 2010\n[01/20]\n";
		write_diz(p1, strlen(p1));
		fails += check(read_diz() == 20, "'Best of 2010' does not hide [01/20]");

		const char *p2 = "Release [disk:01/04]\n";
		write_diz(p2, strlen(p2));
		fails += check(read_diz() == 4, "'[disk:!!/##]' pattern returns 4");
	}

	/* 5. Whitespace-only file shrunk by removespaces() returns 0 cleanly */
	{
		char spaces[256];
		memset(spaces, ' ', sizeof(spaces));
		write_diz(spaces, sizeof(spaces));
		fails += check(read_diz() == 0, "whitespace-only file_id.diz returns 0");
	}

	unlink("file_id.diz");
	return fails ? 1 : 0;
}
