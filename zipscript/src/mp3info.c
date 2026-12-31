/*
 * Copyright (C) 2000-2001  Cedric Tefft <cedric@earthling.net>
 * 
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version.
 * 
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 * 
 * You should have received a copy of the GNU General Public License along with
 * this program; if not, write to the Free Software Foundation, Inc., 675
 * Mass Ave, Cambridge, MA 02139, USA.
 * 
**************************************************************************
 * 
 * 
 * This file is based in part on:
 * 
 * MP3Info 0.5 by Ricardo Cerqueira <rmc@rccn.net> MP3Stat 0.9 by Ed Sweetman
 * <safemode@voicenet.com> and Johannes Overmann <overmann@iname.com>
 * 
 */

#include "mp3info.h"
#include "objects.h"

int		layer_tab  [4] = {0, 3, 2, 1};

int		frequencies[3][4] = {
	{22050, 24000, 16000, 50000},	/* MPEG 2.0 */
	{44100, 48000, 32000, 50000},	/* MPEG 1.0 */
	{11025, 12000, 8000, 50000}	/* MPEG 2.5 */
};

int		bitrate    [2][3][14] = {
	{			/* MPEG 2.0 */
		{32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256},	/* layer 1 */
		{8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160},	/* layer 2 */
		{8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}	/* layer 3 */
	},

	{			/* MPEG 1.0 */
		{32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448},	/* layer 1 */
		{32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384},	/* layer 2 */
		{32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}	/* layer 3 */
	}
};

int		frame_size_index[] = {24000, 72000, 72000};

char           *mode_text[] = {
	"Stereo", "Joint Stereo", "Dual Channel", "Mono"
};

char           *emphasis_text[] = {
	"none", "50/15 microsecs", "reserved", "CCITT J 17"
};

int 
get_first_header(mp3info * mp3, int startpos)
{
	int		k, l = 0, c;
	mp3header	h, h2;
	off_t		valid_start = 0, cur;

	memset(&h, 0, sizeof(h));
	memset(&h2, 0, sizeof(h2));
	if (startpos < 0 || fseeko(mp3->file, (off_t)startpos, SEEK_SET) != 0)
		return 0;
	while (1) {
		while ((c = fgetc(mp3->file)) != 255 && (c != EOF));
		if (c == 255) {
			ungetc(c, mp3->file);
			valid_start = ftello(mp3->file);
			if (valid_start < 0)
				return 0;
			if ((l = get_header(mp3->file, &h))) {
				if (fseeko(mp3->file, (off_t)(l - FRAME_HEADER_SIZE), SEEK_CUR) != 0)
					return 0;
				for (k = 1; k < MIN_CONSEC_GOOD_FRAMES; k++) {
					cur = ftello(mp3->file);
					if (cur < 0 || mp3->datasize - cur < FRAME_HEADER_SIZE)
						break;
					if (!(l = get_header(mp3->file, &h2)))
						break;
					if (!sameConstant(&h, &h2))
						break;
					if (fseeko(mp3->file, (off_t)(l - FRAME_HEADER_SIZE), SEEK_CUR) != 0)
						break;
				}
				if (k == MIN_CONSEC_GOOD_FRAMES) {
					if (fseeko(mp3->file, valid_start, SEEK_SET) != 0)
						return 0;
					memcpy(&(mp3->header), &h2, sizeof(mp3header));
					mp3->header_isvalid = 1;
					return 1;
				}
			}
		} else {
			return 0;
		}
	}

	return 0;
}

/*
 * get_next_header() - read header at current position or look for the next
 * valid header if there isn't one at the current position
 */
int 
get_next_header(mp3info * mp3)
{
	int		l = 0, c, skip_bytes = 0;
	off_t		pos;
	mp3header	h;

	while (1) {
		pos = ftello(mp3->file);
		if (pos < 0 || mp3->datasize - pos < FRAME_HEADER_SIZE) {
			if (skip_bytes)
				mp3->badframes++;
			return 0;
		}
		while ((c = fgetc(mp3->file)) != 255 && c != EOF) {
			pos = ftello(mp3->file);
			if (pos < 0 || mp3->datasize - pos < FRAME_HEADER_SIZE) {
				c = EOF;
				break;
			}
			skip_bytes++;
		}
		if (c == 255) {
			ungetc(c, mp3->file);
			pos = ftello(mp3->file);
			if (pos < 0 || mp3->datasize - pos < FRAME_HEADER_SIZE) {
				if (skip_bytes)
					mp3->badframes++;
				return 0;
			}
			if ((l = get_header(mp3->file, &h))) {
				if (skip_bytes)
					mp3->badframes++;
				if (fseeko(mp3->file, (off_t)(l - FRAME_HEADER_SIZE), SEEK_CUR) != 0)
					return 0;
				return 15 - h.bitrate;
			} else {
				skip_bytes += FRAME_HEADER_SIZE;
			}
		} else {
			if (skip_bytes)
				mp3->badframes++;
			return 0;
		}
	}
}

/*
 * Get next MP3 frame header. Return codes: positive value = Frame Length of
 * this header 0 = No, we did not retrieve a valid frame header
 */
static int
parse_header_bytes(const unsigned char buffer[FRAME_HEADER_SIZE], mp3header *header)
{
	int fl;

	header->sync = (((int)buffer[0] << 4) | ((int)(buffer[1] & 0xE0) >> 4));
	if (buffer[1] & 0x10)
		header->version = (buffer[1] >> 3) & 1;
	else
		header->version = 2;
	header->layer = (buffer[1] >> 1) & 3;
	if ((header->sync != 0xFFE) || (header->layer != 1)) {
		header->sync = 0;
		return 0;
	}
	header->crc = buffer[1] & 1;
	header->bitrate = (buffer[2] >> 4) & 0x0F;
	header->freq = (buffer[2] >> 2) & 0x3;
	header->padding = (buffer[2] >> 1) & 0x1;
	header->extension = (buffer[2]) & 0x1;
	header->mode = (buffer[3] >> 6) & 0x3;
	header->mode_extension = (buffer[3] >> 4) & 0x3;
	header->copyright = (buffer[3] >> 3) & 0x1;
	header->original = (buffer[3] >> 2) & 0x1;
	header->emphasis = (buffer[3]) & 0x3;

	return ((fl = frame_length(header)) >= MIN_FRAME_SIZE ? fl : 0);
}

int 
get_header(FILE * file, mp3header * header)
{
	unsigned char	buffer[FRAME_HEADER_SIZE];

	if (fread(&buffer, FRAME_HEADER_SIZE, 1, file) < 1) {
		header->sync = 0;
		return 0;
	}
	return parse_header_bytes(buffer, header);
}

int 
frame_length(mp3header * header)
{
	int freq;

	if (header->sync != 0xFFE)
		return 1;
	if (header->layer < 1 || header->layer > 3)
		return 0;
	freq = header_frequency(header);
	if (freq <= 0)
		return 0;
	return (frame_size_index[3 - header->layer] * ((header->version & 1) + 1) *
	        header_bitrate(header) / freq) + header->padding;
}

int 
header_layer(mp3header * h)
{
	return layer_tab[h->layer & 3];
}

int 
header_bitrate(mp3header * h)
{
	/* 0 is free format, 15 is reserved; neither has a table entry */
	if (h->bitrate < 1 || h->bitrate > 14 || h->layer < 1 || h->layer > 3)
		return 0;
	return bitrate[h->version & 1][3 - h->layer][h->bitrate - 1];
}

int 
header_frequency(mp3header * h)
{
	if (h->version > 2 || h->freq > 3)
		return 0;
	return frequencies[h->version][h->freq];
}

char           *
header_emphasis(mp3header * h)
{
	return emphasis_text[h->emphasis & 3];
}

char           *
header_mode(mp3header * h)
{
	return mode_text[h->mode & 3];
}

int 
sameConstant(mp3header * h1, mp3header * h2)
{
	if ((h1->version == h2->version) &&
	    (h1->layer == h2->layer) &&
	    (h1->crc == h2->crc) &&
	    (h1->freq == h2->freq) &&
	    (h1->mode == h2->mode) &&
	    (h1->copyright == h2->copyright) &&
	    (h1->original == h2->original) &&
	    (h1->emphasis == h2->emphasis))
		return 1;
	else
		return 0;
}


/*
	This function reads mp3 id3v1 tag data with fixed byte fields.
	The return values of fread's are ignored.
*/
int 
get_id3(mp3info * mp3, struct audio *audio)
{
	int		retcode = 1;
	char	tag[128];

	if (mp3->datasize > 128) {
		if (fseek(mp3->file, -128, SEEK_END)) {
			fprintf(stderr, "ERROR: Couldn't read last 128 bytes of %s!!\n", mp3->filename);
			retcode |= 4;
		} else {
			/* ID3v1: "TAG", title[30], artist[30], album[30], year[4], comment[30], genre[1] */
			if (fread(tag, 1, sizeof(tag), mp3->file) == sizeof(tag) && !memcmp(tag, "TAG", 3)) {
				retcode = 0;
				mp3->id3_isvalid = 1;
				mp3->datasize -= 128;
				memcpy(mp3->id3.title, tag + 3, 30);
				mp3->id3.title[30] = '\0';
				memcpy(mp3->id3.artist, tag + 33, 30);
				mp3->id3.artist[30] = '\0';
				memcpy(mp3->id3.album, tag + 63, 30);
				mp3->id3.album[30] = '\0';
				memcpy(mp3->id3.year, tag + 93, 4);
				mp3->id3.year[4] = '\0';
				memcpy(mp3->id3.comment, tag + 97, 30);
				mp3->id3.comment[30] = '\0';
				if (mp3->id3.comment[28] == '\0') {
					mp3->id3.track[0] = mp3->id3.comment[29];
				}
				mp3->id3.genre[0] = tag[127];

				unpad(mp3->id3.title);
				unpad(mp3->id3.artist);
				unpad(mp3->id3.album);
				unpad(mp3->id3.year);
				unpad(mp3->id3.comment);

				memcpy(&(audio->id3_artist), &(mp3->id3.artist), sizeof(mp3->id3.artist));
				memcpy(&(audio->id3_title), &(mp3->id3.title), sizeof(mp3->id3.title));
				memcpy(&(audio->id3_album), &(mp3->id3.album), sizeof(mp3->id3.album));
				memcpy(&(audio->id3_year), &(mp3->id3.year), sizeof(audio->id3_year));
				audio->id3_genre_id = mp3->id3.genre[0];
			}
		}
	}

	if (retcode) {
		strcpy(audio->id3_year, "0000");
		strcpy(audio->id3_title, "Unknown");
		strcpy(audio->id3_artist, "Unknown");
		strcpy(audio->id3_album, "Unknown");
		audio->id3_genre_id = 255;
        }

	return retcode;
}

/* Remove trailing whitespace from the end of a string */
char           *
unpad(char *string)
{
	size_t		len = strlen(string);

	while (len && isspace((unsigned char)string[len - 1]))
		string[--len] = 0;
	return string;
}

static void
scan_mp3_frames_buffered(mp3info *mp3, off_t data_start, int frame_type[15], int *frames_out)
{
	unsigned char	*buf;
	size_t		buf_cap = 65536;
	size_t		buf_len = 0, buf_pos = 0;
	off_t		file_pos = data_start;
	int		frames = 0;

	if (fseeko(mp3->file, data_start, SEEK_SET) != 0)
		return;
	buf = malloc(buf_cap);
	if (!buf) {
		int _bitrate;
		while ((_bitrate = get_next_header(mp3))) {
			int br_idx = 15 - _bitrate;
			if (br_idx >= 1 && br_idx <= 14) {
				frame_type[br_idx]++;
				frames++;
			}
		}
		*frames_out = frames;
		return;
	}

	while (file_pos + FRAME_HEADER_SIZE <= mp3->datasize) {
		size_t avail = buf_len - buf_pos;
		if (avail < FRAME_HEADER_SIZE) {
			size_t got;
			if (avail > 0)
				memmove(buf, buf + buf_pos, avail);
			buf_pos = 0;
			got = fread(buf + avail, 1, buf_cap - avail, mp3->file);
			buf_len = avail + got;
			if (buf_len < FRAME_HEADER_SIZE)
				break;
		}

		if (buf[buf_pos] != 0xFF) {
			unsigned char *ff = memchr(buf + buf_pos, 0xFF, buf_len - buf_pos);
			if (!ff) {
				file_pos += (off_t)(buf_len - buf_pos);
				buf_pos = buf_len;
				continue;
			}
			file_pos += (off_t)(ff - (buf + buf_pos));
			buf_pos = (size_t)(ff - buf);
			continue;
		}

		{
			mp3header h;
			int fl = parse_header_bytes(buf + buf_pos, &h);
			if (fl > 0) {
				int br_idx = h.bitrate;
				if (br_idx >= 1 && br_idx <= 14) {
					frame_type[br_idx]++;
					frames++;
				}
				file_pos += fl;
				if ((size_t)fl <= buf_len - buf_pos) {
					buf_pos += (size_t)fl;
				} else {
					off_t skip = (off_t)fl - (off_t)(buf_len - buf_pos);
					buf_pos = buf_len = 0;
					if (file_pos + FRAME_HEADER_SIZE > mp3->datasize ||
					    fseeko(mp3->file, skip, SEEK_CUR) != 0)
						break;
				}
			} else {
				/* Matches get_next_header(): get_header() consumed 4 bytes on failure */
				file_pos += FRAME_HEADER_SIZE;
				buf_pos += FRAME_HEADER_SIZE;
			}
		}
	}

	free(buf);
	*frames_out = frames;
}

void
get_mp3_info_at(char *f, struct audio *audio, off_t start_offset)
{
	FILE           *fp;
	mp3info		mp3;

	int		frame_type [15] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
	float		seconds = 0, total_rate = 0;
	int		frames = 0, frame_types = 0, frames_so_far = 0;
	int		vbr_median = -1;
	int		counter = 0;
	mp3header	header;
	struct stat	filestat;
	off_t		data_start = 0;

	if (!(fp = fopen(f, "rb"))) {
		return;
	}
	memset(&mp3, 0, sizeof(mp3info));

	mp3.filename = f;
	mp3.file = fp;

	if (fstat(fileno(fp), &filestat) != 0 || filestat.st_size < 0) {
		fclose(fp);
		return;
	}
	mp3.datasize = filestat.st_size;
	get_id3(&mp3, audio);

	if (start_offset < 0 || start_offset > mp3.datasize)
		start_offset = 0;

	if (get_first_header(&mp3, (int)start_offset) ||
	    (start_offset > 0 && get_first_header(&mp3, 0))) {
		data_start = ftello(mp3.file);
		if (data_start >= 0) {
			scan_mp3_frames_buffered(&mp3, data_start, frame_type, &frames);
			memcpy(&header, &(mp3.header), sizeof(mp3header));
			for (counter = 1; counter < 15; counter++) {
				if (frame_type[counter]) {
					int br;
					frame_types++;
					header.bitrate = counter;
					frames_so_far += frame_type[counter];
					br = header_bitrate(&header);
					if (br > 0) {
						seconds += ((float)frame_length(&header) * (float)frame_type[counter]) /
							((float)br * 125.0f);
						total_rate += (float)br * (float)frame_type[counter];
					}
					if ((vbr_median == -1) && (frames_so_far >= frames / 2))
						vbr_median = counter;
				}
			}
			mp3.seconds = (int)(seconds + 0.5);
			mp3.header.bitrate = vbr_median;
			mp3.frames = frames;
			mp3.vbr_average = (frames > 0) ? (total_rate / (float)frames) : 0.0f;
			if (frame_types > 1) {
				mp3.vbr = 1;
			}
		}
	}
	fclose(mp3.file);
	if ((mp3.vbr || *audio->bitrate == '0') && mp3.vbr_average > 0.0f)
		snprintf(audio->bitrate, sizeof(audio->bitrate), "%.0f", (mp3.vbr_average));
}

void
get_mp3_info(char *f, struct audio *audio)
{
	get_mp3_info_at(f, audio, 0);
}

/*
 * int main(void) { FILE *fp; char b[32]; sprintf(b, "VBR %.0f",
 * get_mp3_info("test.mp3")); printf("%s\n",b); return 0; }
 */
