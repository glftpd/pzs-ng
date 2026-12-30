#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

#include "dizreader.h"

/*
 * ? = any char
 * & = character is not ... (ie &/ = character is not /)
 * &! = character is not 0-9, o or x
 * # = total disk count
 * ! = chars 0-9, o & x
 *
 * !!! USE LOWERCASE !!!
 */
const char * const search[] = {
		"[?!/##]",
		"(?!/##)",
		"[?!!/###]",
		"(?!!/###)",
		"[?/#]",
		"[?/##]",
		"(?/#)",
		"[disk:!!/##]",
		"[disk:?!/##]",
		"o?/o#",
		"disks[!!/##",
		" !/# ",
		" !!/##&/&!",
		"&/!!/## ",
		"[!!/#]",
		": ?!/##&/",
		"xx/##",
		"<!!/##>",
		"x/##",
		"! of #",
		"? of #",
		"x of #",
		"ox of o#",
		"!! of ##",
		"?! of ##",
		"xx of ##"};

const size_t search_size = sizeof(search) / sizeof(char*);

void 
removespaces(char *instr, int l)
{
	int spaces = 0;
	int j = 0;
	int cnt;

	if (l < 0)
		return;
	for (cnt = 0; cnt < l; cnt++)
		switch (instr[cnt]) {
		case '\0':
		case ' ':
		case '\n':
		case '\r':
			if (!spaces)
				instr[j++] = ' ';
			spaces++;
			break;
		default:
			instr[j++] = (char)tolower((unsigned char)instr[cnt]);
			spaces = 0;
			break;
		}
	instr[j] = 0;
}

int 
read_diz(void)
{
	int		pos, fd, diskc, skip_count;
	ssize_t		tgt;
	int		dlen, cnt, cnt2, cnt3, matches, slen;
	char		data[4096];
	char		disks[4];

	fd = open("file_id.diz", O_RDONLY | O_NONBLOCK);
	if (fd < 0)
		return 0;
	while ((tgt = read(fd, data, sizeof(data) - 1)) > 0) {	/* removespaces() NUL-terminates at data[dlen] */
		removespaces(data, (int)tgt);
		dlen = (int)strlen(data);

		for (cnt = 0; cnt < dlen; cnt++)
			for (cnt2 = 0; cnt2 < (int)search_size; cnt2++) {
				pos = matches = skip_count = 0;
				disks[0] = disks[1] = disks[2] = disks[3] = '\0';
				slen = (int)strlen(search[cnt2]);
				for (cnt3 = 0; cnt3 < slen - skip_count && cnt + cnt3 < dlen; cnt3++) {
					unsigned char ch = (unsigned char)data[cnt + cnt3];
					switch (search[cnt2][cnt3 + skip_count]) {
					case '#':
						if (isdigit(ch) || ch == ' ' || ch == 'o') {
							/* Written back on purpose: it keeps "? of #" from matching
							 * titles like "Best of 2010" as a disk count. */
							if (ch == 'o')
								data[cnt + cnt3] = '0';
							matches++;
							if (pos < (int)sizeof(disks) - 1)
								disks[pos++] = data[cnt + cnt3];
						}
						break;
					case '?':
						matches++;
						break;
					case '!':
						if (isdigit(ch) || ch == 'o' || ch == 'x')
							matches++;
						break;
					case '&':
						skip_count++;
						if (cnt3 + skip_count < slen &&
						    !(search[cnt2][cnt3 + skip_count] == '!' &&
						      (isdigit(ch) || ch == 'o' || ch == 'x')) &&
						    data[cnt + cnt3] != search[cnt2][cnt3 + skip_count])
							matches++;
						break;
					default:
						if (search[cnt2][cnt3 + skip_count] == data[cnt + cnt3])
							matches++;
						break;
					}
				}
				disks[pos] = '\0';
				if (matches == slen - skip_count && (diskc = (int)strtol(disks, NULL, 10)) > 0) {
					close(fd);
					return diskc;
				}
			}
	}
	close(fd);
	return 0;
}
