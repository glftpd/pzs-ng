/* Regression harness for check_rarfile() (RAR4 and RAR5 password detection).
 * Verifies:
 *   1. Non-RAR and truncated files return 0 cleanly (no UB/uninitialized reads).
 *   2. RAR4 plain returns 0; RAR4 -p (file flag 0x04), RAR4 2nd-file -p, and
 *      RAR4 -hp (main header flag 0x80) return 1.
 *   3. RAR5 plain (with non-crypt extra record) returns 0; RAR5 -p (FHEXTRA_CRYPT
 *      extra record 0x01 after another extra record) and RAR5 -hp (HEAD_CRYPT type 4)
 *      return 1; malformed/truncated RAR5 returns 0 safely.
 * Prints RESULT:PASS or RESULT:FAIL. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "race-file.h"

static int check(int cond, const char *what)
{
	printf("RESULT:%s %s\n", cond ? "PASS" : "FAIL", what);
	return cond ? 0 : 1;
}

static int write_bytes(const char *path, const uint8_t *buf, size_t len)
{
	int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
	if (fd == -1)
		return -1;
	if (len && write(fd, buf, len) != (ssize_t)len) {
		close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

int main(void)
{
	/* 1. Non-RAR and truncated files */
	static const uint8_t tiny[3] = { 'R', 'a', 'r' };
	static const uint8_t plain_txt[16] = "hello world 1234";

	/* 2. RAR4 fixtures */
	/* RAR4 plain: sig(7) + MAIN_HEAD(13, flags=0) + FILE_HEAD(15, flags=0x8000, add=2) + data(2) + ENDARC(7) */
	static const uint8_t rar4_plain[] = {
		0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x00,
		0x00, 0x00, 0x73, 0x00, 0x00, 0x0D, 0x00, 0, 0, 0, 0, 0, 0,
		0x00, 0x00, 0x74, 0x00, 0x80, 0x0F, 0x00, 0x02, 0x00, 0x00, 0x00, 0, 0, 0, 0,
		0xAA, 0xBB,
		0x00, 0x00, 0x7B, 0x00, 0x40, 0x07, 0x00
	};
	/* RAR4 file password (-p): FILE_HEAD flags = 0x8004 */
	static const uint8_t rar4_file_pw[] = {
		0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x00,
		0x00, 0x00, 0x73, 0x00, 0x00, 0x0D, 0x00, 0, 0, 0, 0, 0, 0,
		0x00, 0x00, 0x74, 0x04, 0x80, 0x0F, 0x00, 0x02, 0x00, 0x00, 0x00, 0, 0, 0, 0,
		0xAA, 0xBB
	};
	/* RAR4 2nd file password: 1st FILE_HEAD unencrypted (add=3), 2nd FILE_HEAD flags = 0x8004 */
	static const uint8_t rar4_second_pw[] = {
		0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x00,
		0x00, 0x00, 0x73, 0x00, 0x00, 0x0D, 0x00, 0, 0, 0, 0, 0, 0,
		0x00, 0x00, 0x74, 0x00, 0x80, 0x0B, 0x00, 0x03, 0x00, 0x00, 0x00,
		0x11, 0x22, 0x33,
		0x00, 0x00, 0x74, 0x04, 0x80, 0x0B, 0x00, 0x00, 0x00, 0x00, 0x00
	};
	/* RAR4 header encryption (-hp): MAIN_HEAD flags = 0x0080 */
	static const uint8_t rar4_hdr_pw[] = {
		0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x00,
		0x00, 0x00, 0x73, 0x80, 0x00, 0x0D, 0x00, 0, 0, 0, 0, 0, 0,
		0xDE, 0xAD, 0xBE, 0xEF, 0xCA, 0xFE
	};

	/* 3. RAR5 fixtures */
	/* RAR5 plain: sig(8) + MAIN(type=1, flags=0) + FILE(type=2, flags=EXTRA|DATA, extra=Time(0x03), data=2) + ENDARC(type=5) */
	static const uint8_t rar5_plain[] = {
		0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x01, 0x00,
		/* MAIN: crc(4), size=3, type=1, flags=0, arch_flags=0 */
		0, 0, 0, 0, 0x03, 0x01, 0x00, 0x00,
		/* FILE: crc(4), size=10, type=2, flags=3(EXTRA|DATA), extra_sz=4, data_sz=2, body(2), extra=[sz=3, type=3(Time), 0, 0] */
		0, 0, 0, 0, 0x0A, 0x02, 0x03, 0x04, 0x02, 0x00, 0x00, 0x03, 0x03, 0x00, 0x00,
		/* data(2) */
		0xAA, 0xBB,
		/* ENDARC: crc(4), size=3, type=5, flags=0, end_flags=0 */
		0, 0, 0, 0, 0x03, 0x05, 0x00, 0x00
	};
	/* RAR5 file password (-p): FILE extra has Time(0x03) followed by FHEXTRA_CRYPT(0x01) */
	static const uint8_t rar5_file_pw[] = {
		0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x01, 0x00,
		0, 0, 0, 0, 0x03, 0x01, 0x00, 0x00,
		/* FILE: crc(4), size=13, type=2, flags=3(EXTRA|DATA), extra_sz=7, data_sz=2, body(2),
		 * extra = [sz=2, type=3, 0x00] [sz=3, type=1(CRYPT), 0x00, 0x00] */
		0, 0, 0, 0, 0x0D, 0x02, 0x03, 0x07, 0x02, 0x00, 0x00,
		0x02, 0x03, 0x00,
		0x03, 0x01, 0x00, 0x00,
		0xAA, 0xBB
	};
	/* RAR5 header encryption (-hp): HEAD_CRYPT (type=4) immediately after signature */
	static const uint8_t rar5_hdr_pw[] = {
		0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x01, 0x00,
		0, 0, 0, 0, 0x06, 0x04, 0x00, 0x00, 0x00, 0x0F, 0x00
	};
	/* RAR5 malformed/truncated: absurd header size and truncated vint */
	static const uint8_t rar5_bad[] = {
		0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x01, 0x00,
		0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0x7F
	};

	if (write_bytes("tiny.bin", tiny, sizeof(tiny)) != 0 ||
	    write_bytes("plain.txt", plain_txt, sizeof(plain_txt)) != 0 ||
	    write_bytes("r4_plain.rar", rar4_plain, sizeof(rar4_plain)) != 0 ||
	    write_bytes("r4_fpw.rar", rar4_file_pw, sizeof(rar4_file_pw)) != 0 ||
	    write_bytes("r4_2pw.rar", rar4_second_pw, sizeof(rar4_second_pw)) != 0 ||
	    write_bytes("r4_hpw.rar", rar4_hdr_pw, sizeof(rar4_hdr_pw)) != 0 ||
	    write_bytes("r5_plain.rar", rar5_plain, sizeof(rar5_plain)) != 0 ||
	    write_bytes("r5_fpw.rar", rar5_file_pw, sizeof(rar5_file_pw)) != 0 ||
	    write_bytes("r5_hpw.rar", rar5_hdr_pw, sizeof(rar5_hdr_pw)) != 0 ||
	    write_bytes("r5_bad.rar", rar5_bad, sizeof(rar5_bad)) != 0)
		return check(0, "create rar fixture files");

	if (check(check_rarfile("tiny.bin") == 0 && check_rarfile("plain.txt") == 0,
	          "non-RAR and truncated files return 0"))
		return 1;
	if (check(check_rarfile("r4_plain.rar") == 0, "RAR4 unencrypted returns 0"))
		return 1;
	if (check(check_rarfile("r4_fpw.rar") == 1, "RAR4 file-encrypted (-p) returns 1"))
		return 1;
	if (check(check_rarfile("r4_2pw.rar") == 1, "RAR4 second-file-encrypted returns 1"))
		return 1;
	if (check(check_rarfile("r4_hpw.rar") == 1, "RAR4 header-encrypted (-hp) returns 1"))
		return 1;
	if (check(check_rarfile("r5_plain.rar") == 0, "RAR5 unencrypted returns 0"))
		return 1;
	if (check(check_rarfile("r5_fpw.rar") == 1, "RAR5 file-encrypted (-p) returns 1"))
		return 1;
	if (check(check_rarfile("r5_hpw.rar") == 1, "RAR5 header-encrypted (-hp) returns 1"))
		return 1;
	return check(check_rarfile("r5_bad.rar") == 0, "malformed/truncated RAR5 returns 0 safely");
}
