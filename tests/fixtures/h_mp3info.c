/* Unit regressions for mp3info.c: EOF termination in get_next_header(),
 * real field comparison in sameConstant(), and accurate/safe VBR bitrate math. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "objects.h"
#include "mp3info.h"
#include "multimedia.h"

static int check(int ok, const char *msg)
{
	printf("RESULT:%s %s\n", ok ? "PASS" : "FAIL", msg);
	return ok ? 0 : 1;
}

static void write_frame(FILE *fp, int br_idx)
{
	static const int kbps[16] = {
		0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0
	};
	unsigned char hdr[4];
	int flen = 144000 * kbps[br_idx] / 44100;
	unsigned char zeros[1200];

	memset(zeros, 0, sizeof(zeros));
	hdr[0] = 0xFF;
	hdr[1] = 0xFB; /* MPEG-1, Layer III, no CRC */
	hdr[2] = (unsigned char)((br_idx << 4) | 0x00); /* 44.1 kHz, no padding */
	hdr[3] = 0x00; /* Stereo */
	fwrite(hdr, 1, 4, fp);
	fwrite(zeros, 1, (size_t)(flen - 4), fp);
}

int main(void)
{
	int fails = 0;

	/* 1. sameConstant() must compare MPEG stream constants, not only sync */
	{
		mp3header a, b;
		memset(&a, 0, sizeof(a));
		memset(&b, 0, sizeof(b));
		a.sync = b.sync = 0xFFE;
		a.version = b.version = 1;
		a.layer = b.layer = 1;
		a.freq = b.freq = 0;
		a.mode = b.mode = 0;
		a.bitrate = 9;
		b.bitrate = 11;
		b.padding = 1;
		fails += check(sameConstant(&a, &b) == 1,
		               "sameConstant() allows VBR bitrate/padding changes");

		b.freq = 1;
		fails += check(sameConstant(&a, &b) == 0,
		               "sameConstant() rejects mismatched sample rate");

		b.freq = 0;
		b.version = 0;
		fails += check(sameConstant(&a, &b) == 0,
		               "sameConstant() rejects mismatched MPEG version");
	}

	/* 2. get_next_header() must not loop forever when EOF precedes datasize */
	{
		mp3info m;
		FILE *fp = fopen("eof_short.mp3", "wb");
		unsigned char buf[32];

		memset(buf, 0, sizeof(buf));
		fwrite(buf, 1, sizeof(buf), fp);
		fclose(fp);

		memset(&m, 0, sizeof(m));
		m.filename = "eof_short.mp3";
		m.file = fopen("eof_short.mp3", "rb");
		m.datasize = 4096; /* larger than actual file */
		alarm(2);
		int rc = get_next_header(&m);
		alarm(0);
		fclose(m.file);
		unlink("eof_short.mp3");
		fails += check(rc == 0,
		               "get_next_header() terminates on EOF when datasize exceeds file length");
	}

	/* 3. VBR average bitrate divides by frames (not frames-1) and never yields nan/inf */
	{
		struct audio a;
		FILE *fp = fopen("vbr4.mp3", "wb");

		/* 2 frames @ 128 kbps (idx 9) + 2 frames @ 192 kbps (idx 11) -> avg 160 kbps */
		write_frame(fp, 9);
		write_frame(fp, 11);
		write_frame(fp, 9);
		write_frame(fp, 11);
		fclose(fp);

		memset(&a, 0, sizeof(a));
		strcpy(a.bitrate, "0");
		get_mp3_info("vbr4.mp3", &a);
		unlink("vbr4.mp3");
		fails += check(strcmp(a.bitrate, "160") == 0,
		               "get_mp3_info() computes exact 160 kbps average for 4-frame VBR");
	}

	/* 4. Bounds guards on invalid header fields */
	{
		mp3header bad;
		memset(&bad, 0, sizeof(bad));
		bad.sync = 0xFFE;
		bad.layer = 0; /* reserved */
		bad.bitrate = 9;
		bad.version = 99;
		bad.freq = 99;
		fails += check(header_bitrate(&bad) == 0 && header_frequency(&bad) == 0 &&
		               frame_length(&bad) == 0,
		               "invalid header layer/version/freq safely return 0");
	}

	return fails ? 1 : 0;
}
