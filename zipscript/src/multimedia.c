#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <ctype.h>
#include <stdint.h>
#include <sys/stat.h>
#include "mp3info.h"
#include "objects.h"
#include "multimedia.h"
#include "zsfunctions.h"
#include "helpfunctions.h"

#include "avi.h"
#include "audio.h"
#include "video.h"

#ifdef HAVE_FLAC_HEADERS

#include <FLAC/metadata.h>
#include <FLAC/format.h>

#endif

char *genre_s[] = {
	"Blues", "Classic Rock", "Country", "Dance",
	"Disco", "Funk", "Grunge", "Hip-Hop",
	"Jazz", "Metal", "New Age", "Oldies",
	"Other", "Pop", "R&B", "Rap",
	"Reggae", "Rock", "Techno", "Industrial",
	"Alternative", "Ska", "Death Metal", "Pranks",
	"Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop",
	"Vocal", "Jazz+Funk", "Fusion", "Trance",
	"Classical", "Instrumental", "Acid", "House",
	"Game", "Sound Clip", "Gospel", "Noise",
	"AlternRock", "Bass", "Soul", "Punk",
	"Space", "Meditative", "Instrumental Pop", "Instrumental Rock",
	"Ethnic", "Gothic", "Darkwave", "Techno-Industrial",
	"Electronic", "Pop-Folk", "Eurodance", "Dream",
	"Southern Rock", "Comedy", "Cult", "Gangsta",
	"Top 40", "Christian Rap", "Pop_Funk", "Jungle",
	"Native American", "Cabaret", "New Wave", "Psychedelic",
	"Rave", "Showtunes", "Trailer", "Lo-Fi",
	"Tribal", "Acid Punk", "Acid Jazz", "Polka",
	"Retro", "Musical", "Rock & Roll", "Hard Rock",
	"Folk", "Folk-Rock", "National Folk", "Swing",
	"Fast Fusion", "Bebob", "Latin", "Revival",
	"Celtic", "Bluegrass", "Avantgarde", "Gothic Rock",
	"Progressive Rock", "Psychedelic Rock", "Symphonic Rock", "Slow Rock",
	"Big Band", "Chorus", "Easy Listening", "Acoustic",
	"Humour", "Speech", "Chanson", "Opera",
	"Chamber Music", "Sonata", "Symphony", "Booty Bass",
	"Primus", "Porn Groove", "Satire", "Slow Jam",
	"Club", "Tango", "Samba", "Folklore",
	"Ballad", "Power Ballad", "Rhythmic Soul", "Freestyle",
	"Duet", "Punk Rock", "Drum Solo", "A cappella",
	"Euro-House", "Dance Hall", "Goa", "Drum & Bass",
	"Club House", "Hardcore", "Terror", "Indie",
	"BritPop", "Negerpunk", "Polsk Punk", "Beat",
	"Christian Gangsta Rap", "Heavy Metal", "Black Metal", "Crossover",
	"Contemporary Christian", "Christian Rock", "Merengue", "Salsa",
	"Thrash Metal", "Anime", "JPop", "Synthpop",
	"Abstract", "Art Rock", "Baroque", "Bhangra",
	"Big Beat", "Breakbeat", "Chillout", "Downtempo",
	"Dub", "EBM", "Eclectic", "Electro", "Electroclash",
	"Emo", "Experimental", "Garage", "Global",
	"IDM", "Illbient", "Industro-Goth", "Jam Band",
	"Krautrock", "Leftfield", "Lounge", "Math Rock",
	"New Romantic", "Nu-Breakz", "Post-Punk", "Post-Rock",
	"Psytrance", "Shoegaze", "Space Rock", "Trop Rock",
	"World Music", "Neoclassical", "Audiobook", "Audio Theatre",
	"Neue Deutsche Welle", "Podcast", "Indie Rock", "G-Funk",
	"Dubstep", "Garage Rock", "Psybient", "Unknown"
};
unsigned char genre_count=193;

char *fps_s[] = {"Unknown", "23.976", "24", "25", "29.97", "30", "50", "59.94", "60"};
char *layer_s[] = {"Unknown", "Layer III", "Layer II", "Layer I", "None"};
char *codec_s[] = {"Mpeg 2.5", "Unknown", "Mpeg 2", "Mpeg 1", "FLAC"};
char *chanmode_s[] = {"Stereo", "Joint Stereo", "Dual Channel", "Single Channel", "Unknown"};
char *flac_chanmode_s[] = {"Unknown", "1 Channel", "2 Channels", "3 Channels", "4 Channels", "5 Channels", "6 Channels", "7 Channels", "8 Channels"};

char           *
get_preset(char vbr_header[4])
{
	int		preset;
	static char	returnval[10];
	memset(returnval, 0, 10);

	preset = ((unsigned char)vbr_header[0] & 7) * 256 + (unsigned char)vbr_header[1];

	strcpy(returnval, "NA");
	switch (preset) {
	case 1000:
		strcpy(returnval, "APR");
		break;		/* r3mix         */
	case 1001:
		strcpy(returnval, "APS");
		break;		/* standard      */
	case 1002:
		strcpy(returnval, "APE");
		break;		/* extreme       */
	case 1003:
		strcpy(returnval, "API");
		break;		/* insane        */
	case 1004:
		strcpy(returnval, "FAPS");
		break;		/* fast standard */
	case 1005:
		strcpy(returnval, "FAPE");
		break;		/* fast extreme  */
	case 1006:
		strcpy(returnval, "APM");
		break;		/* medium        */
	case 1007:
		strcpy(returnval, "FAPM");
		break;		/* fast medium   */
	case 320:
		strcpy(returnval, "INSANE");
		break;		/* insane        */
	case 410:
		strcpy(returnval, "V9");
		break;          /* V9   */
	case 420:
		strcpy(returnval, "V8");
		break;          /* V8   */
	case 430:
		strcpy(returnval, "V7");
		break;          /* V7   */
	case 440:
		strcpy(returnval, "V6");
		break;          /* V6   */
	case 450:
		strcpy(returnval, "V5");
		break;          /* V5   */
	case 460:
		strcpy(returnval, "V4");
		break;          /* V4   */
	case 470:
		strcpy(returnval, "V3");
		break;          /* V3   */
	case 480:
		strcpy(returnval, "V2");
		break;          /* V2   */
	case 490:
		strcpy(returnval, "V1");
		break;          /* V1   */
	case 500:
		strcpy(returnval, "V0");
		break;          /* V0   */
	}
	return returnval;
}


/*
 * First Version:	20111207	Sked
 * Modified:		20170615	Sked
 * Description: Umbrella for the different get_*_audio_info functions where
 *		the correct function is chosen based on the fileextension.
 *		This makes it easier to add new audioformats.
 */
void
get_audio_info(char *f, struct audio *audio)
{
	char *ext, *p;

	if (!f || !audio)
		return;

	/* defaults */
	strcpy(audio->id3_year, "0000");
	strcpy(audio->id3_title, "Unknown");
	strcpy(audio->id3_artist, "Unknown");
	strcpy(audio->id3_album, "Unknown");
	strcpy(audio->vbr_version_string, "Unknown");
	strcpy(audio->vbr_preset, "NA");
	strcpy(audio->vbr_stereo_mode, "Undefined");
	strcpy(audio->vbr_unwise, "No");
	strcpy(audio->vbr_source, "Unknown");
	strcpy(audio->samplingrate, "0");
	strcpy(audio->bitrate, "0");
	audio->id3_genre = genre_s[genre_count - 1];
	audio->id3_genre_id = genre_count - 1;
	audio->is_vbr = 1;
	audio->vbr_oldnew = audio->vbr_quality = audio->vbr_minimum_bitrate = audio->vbr_noiseshaping = 0;
	audio->codec = codec_s[1];
	audio->channelmode = chanmode_s[4];
	audio->layer = layer_s[0];

	if (f != NULL && (ext = find_last_of(f, ".")) != NULL) {
		if (!strcasecmp(".mp3", ext)) {
			get_mpeg_audio_info(f, audio);

#ifdef HAVE_FLAC_HEADERS
		} else if (!strcasecmp(".flac", ext)) {
			audio->codec = codec_s[4];
			audio->channelmode = flac_chanmode_s[0];
			audio->layer = layer_s[4];
			get_flac_audio_info(f, audio);
#endif

		} else {
			d_log("multimedia.c: get_audio_info() - Received %s as fileextension but no libs present to get metadata.\n", ext);
			return;
		}

		/* cleanup id3_artist/title/album */
		/* remove prefixing whitespace chars (space, formfeed,
		 * newline, carriage return, horizontal and vertical tab)
		 */
		p = prestrip_chars(audio->id3_artist, WHITESPACE_STR);
		memmove(audio->id3_artist, p, strlen(p) + 1);
		p = prestrip_chars(audio->id3_title, WHITESPACE_STR);
		memmove(audio->id3_title, p, strlen(p) + 1);
		p = prestrip_chars(audio->id3_album, WHITESPACE_STR);
		memmove(audio->id3_album, p, strlen(p) + 1);
		/* remove trailing whitespace chars (same as prefixing) */
		tailstrip_chars(audio->id3_artist, WHITESPACE_STR);
		tailstrip_chars(audio->id3_title, WHITESPACE_STR);
		tailstrip_chars(audio->id3_album, WHITESPACE_STR);
		/* remove bad chars from the complete string (like above but without space and including backspace) */
		strip_chars(audio->id3_artist, BAD_STR);
		strip_chars(audio->id3_title, BAD_STR);
		strip_chars(audio->id3_album, BAD_STR);
		/* convert 'k' and 'o' to numbers and verify all are digits */
		if (tolower((unsigned char)audio->id3_year[1]) == 'k') { /* like 2k2 */
			audio->id3_year[3] = audio->id3_year[2];
			audio->id3_year[1] = audio->id3_year[2] = '0';
		} else if (tolower((unsigned char)audio->id3_year[1]) == 'o' ||
				tolower((unsigned char)audio->id3_year[2]) == 'o' ||
				tolower((unsigned char)audio->id3_year[3]) == 'o') {
			if (tolower((unsigned char)audio->id3_year[1]) == 'o') { /* like 2oo2 */
				audio->id3_year[1] = '0';
			}
			if (tolower((unsigned char)audio->id3_year[2]) == 'o') {
				audio->id3_year[2] = '0';
			}
			if (tolower((unsigned char)audio->id3_year[3]) == 'o') {
				audio->id3_year[3] = '0';
			}
		}
		if (!isdigit((unsigned char)audio->id3_year[0]) ||
				!isdigit((unsigned char)audio->id3_year[1]) ||
				!isdigit((unsigned char)audio->id3_year[2]) ||
				!isdigit((unsigned char)audio->id3_year[3])) {
			memset(audio->id3_year, '0', 4);
		}
	}
}

static size_t
read_window_at(int fd, off_t offset, unsigned char *buf, size_t len)
{
	size_t done = 0;

	if (offset < 0 || lseek(fd, offset, SEEK_SET) < 0)
		return 0;
	while (done < len) {
		ssize_t r = read(fd, buf + done, len - done);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		if (r == 0)
			break;
		done += (size_t)r;
	}
	return done;
}

/*
 * Updated     : 01.22.2002 Author      : Dark0n3
 * 
 * Description : Reads MPEG header from file and stores info to 'audio'.
 */
void 
get_mpeg_audio_info(char *f, struct audio *audio)
{
	int		fd;
	int		n;
	unsigned char	header[4] = {0};
	unsigned char	vbr_header[4] = {0};
	unsigned char	xing_header1[4] = {0}, xing_header2[4] = {0}, xing_header3[4] = {0};
	unsigned char	fraunhofer_header[4] = {0};
	unsigned char	version;
	unsigned char	layer;
	unsigned char	t_bitrate;
	unsigned char	t_samplingrate;
	unsigned char	channelmode;
	short int	bitrate = 0;
	short int	br_v1_l3[] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
	short int	br_v1_l2[] = {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0};
	short int	br_v1_l1[] = {0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448, 0};
	short int	br_v2_l1[] = {0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256, 0};
	short int	br_v2_l23[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
	unsigned int	samplingrate = 0;
	unsigned int	sr_v1[] = {44100, 48000, 32000, 0};
	unsigned int	sr_v2[] = {22050, 24000, 16000, 0};
	unsigned int	sr_v25[] = {11025, 12000, 8000, 0};
	int		audio_header_start = 0;
	int		t1;
	unsigned char	vbr_misc = 0;
	unsigned char	vbr_byte = 0;

	d_log("multimedia.c: get_mpeg_audio_info() - starting: %s\n", f);

	fd = open(f, O_RDONLY);
	if (fd < 0) {
		d_log("multimedia.c: get_mpeg_audio_info() - could not open file '%s': %s\n", f, strerror(errno));

		return;
	}

	/* Skip ID3v2 header if present, as it may contain chars resembling an mp3 header */
	if ((audio_header_start = get_audio_header_start(fd)) < 0) {
		d_log("multimedia.c: get_mpeg_audio_info() - error finding offset: %s\n", strerror(errno));
		close(fd);
		return;
	}
	if (lseek(fd, audio_header_start, SEEK_SET) < 0) {
		close(fd);
		return;
	}

	/* Buffered frame-sync search (replaces 1-2 byte read() syscalls) */
	n = 2;
	{
		unsigned char sbuf[4096];
		size_t slen = 0, spos = 0;
		int have_ff = 0;

		for (;;) {
			if (spos >= slen) {
				ssize_t r = read(fd, sbuf, sizeof(sbuf));
				if (r <= 0) {
					if (r < 0 && errno == EINTR)
						continue;
					break;
				}
				slen = (size_t)r;
				spos = 0;
			}
			if (have_ff) {
				unsigned char b1 = sbuf[spos++];
				if (b1 >= 224) {
					header[0] = 255;
					header[1] = b1;
					/* Read remaining 2 header bytes from buffer or fd */
					{
						size_t need = 2, got = 0;
						while (got < need && spos < slen)
							header[2 + got++] = sbuf[spos++];
						while (got < need) {
							ssize_t r = read(fd, header + 2 + got, need - got);
							if (r < 0 && errno == EINTR)
								continue;
							if (r <= 0) {
								d_log("multimedia.c: get_mpeg_audio_info() - short read on frame header, aborting parse.\n");
								close(fd);
								return;
							}
							got += (size_t)r;
						}
					}
					n = 0;
					break;
				}
				have_ff = (b1 == 255);
				continue;
			}
			{
				unsigned char *ff = memchr(sbuf + spos, 255, slen - spos);
				if (!ff) {
					spos = slen;
				} else {
					spos = (size_t)(ff - sbuf) + 1;
					have_ff = 1;
				}
			}
		}
	}

	/*
	 * mp3 header: AAAAAAAA AAABBCCD EEEEFFGH IIJJKLMM A - Frame sync B -
	 * MPEG audio version (version) C - Layer (layer) D - Protected by
	 * CRC (protected) E - Bitrate (t_bitrate) F - Sampling rate
	 * (t_samplingrate) G - Padding H - Private bit I - Channel mode
	 * (channelmode) J - Mode extension, K - Copyright L - Original, M -
	 * Emphasis
	 */
	if (n == 0) {
		unsigned char vbr_win[184];
		size_t vbr_len;

		*(header + 1) -= 224;

		version = (*(header + 1)) >> 3;
		layer = (*(header + 1) >> 1) & ((1 << 2) - 1);	/* Nasty code, keeps CC
								 * in 'layer'. (layer =
								 * (*(header + 1) -
								 * (version << 3)) >> 1) */
		t_bitrate = (*(header + 2)) >> 4;
		t_samplingrate = (*(header + 2) >> 2) & ((1 << 2) - 1);	/* Nasty code, keeps FF
									 * in 't_samplingrate'.
									 * (t_samplingrate =
									 * *(header + 2) -
									 * (t_bitrate << 4) >>
									 * 2) */

		switch (version) {
		case 0:
			samplingrate = sr_v25[t_samplingrate];
			/* FALLTHROUGH - MPEG 2.5 uses the MPEG 2 bitrate tables */
		case 2:
			if (!samplingrate)
				samplingrate = sr_v2[t_samplingrate];
			switch (layer) {
			case 3:
				bitrate = br_v2_l1[t_bitrate];
				break;
			case 1:
			case 2:
				bitrate = br_v2_l23[t_bitrate];
				break;
			}
			break;
		case 3:
			samplingrate = sr_v1[t_samplingrate];
			switch (layer) {
			case 1:
				bitrate = br_v1_l3[t_bitrate];
				break;
			case 2:
				bitrate = br_v1_l2[t_bitrate];
				break;
			case 3:
				bitrate = br_v1_l1[t_bitrate];
				break;
			}
			break;
		}
		channelmode = (*(header + 3)) >> 6;

		snprintf(audio->samplingrate, sizeof(audio->samplingrate), "%i", samplingrate);
		snprintf(audio->bitrate, sizeof(audio->bitrate), "%i", bitrate);
		audio->codec = codec_s[version];
		audio->layer = layer_s[layer];
		audio->channelmode = chanmode_s[channelmode];

		/* LAME VBR TAG: read the entire 184-byte window in a single read() */
		vbr_len = read_window_at(fd, (off_t)audio_header_start, vbr_win, sizeof(vbr_win));
		if (vbr_len >= 13 + 4)
			memcpy(xing_header1, vbr_win + 13, 4);
		else
			memset(xing_header1, 0, sizeof(xing_header1));
		if (vbr_len >= 21 + 4)
			memcpy(xing_header2, vbr_win + 21, 4);
		else
			memset(xing_header2, 0, sizeof(xing_header2));
		if (vbr_len >= 36 + 4)
			memcpy(xing_header3, vbr_win + 36, 4);
		else
			memset(xing_header3, 0, sizeof(xing_header3));
		memcpy(fraunhofer_header, xing_header3, sizeof(fraunhofer_header));

		if (memcmp(xing_header1, "Xing", 4) == 0 ||
		    memcmp(xing_header2, "Xing", 4) == 0 ||
		    memcmp(xing_header2, "LAME", 4) == 0 ||
		    memcmp(xing_header3, "Xing", 4) == 0 ||
		    memcmp(fraunhofer_header, "VBRI", 4) == 0) {

			if (vbr_len >= 165 + 1) {
				vbr_byte = vbr_win[165];
				audio->vbr_oldnew = (char)((vbr_byte & 4) >> 2); /* vbr method (vbr-old, vbr-new) */
			}

			if (vbr_len >= 180 + 1) {
				vbr_misc = vbr_win[180];
				audio->vbr_noiseshaping = (vbr_misc & 3); /* vbr noiseshaping */
				if (((vbr_misc & 28) >> 2) == 0)
					sprintf(audio->vbr_stereo_mode, "Mono");
				else if (((vbr_misc & 28) >> 2) == 1)
					sprintf(audio->vbr_stereo_mode, "Stereo");
				else if (((vbr_misc & 28) >> 2) == 2)
					sprintf(audio->vbr_stereo_mode, "Dual");
				else if (((vbr_misc & 28) >> 2) == 3)
					sprintf(audio->vbr_stereo_mode, "Joint");
				else if (((vbr_misc & 28) >> 2) == 4)
					sprintf(audio->vbr_stereo_mode, "Force");
				else if (((vbr_misc & 28) >> 2) == 5)
					sprintf(audio->vbr_stereo_mode, "Auto");
				else if (((vbr_misc & 28) >> 2) == 6)
					sprintf(audio->vbr_stereo_mode, "Intensity");
				if (((vbr_misc & 32) >> 5))
					sprintf(audio->vbr_unwise, "Yes");
				if (((vbr_misc & 192) >> 6) == 0)
					sprintf(audio->vbr_source, "<32.000Hz");
				else if (((vbr_misc & 192) >> 6) == 1)
					sprintf(audio->vbr_source, "44.100Hz");
				else if (((vbr_misc & 192) >> 6) == 2)
					sprintf(audio->vbr_source, "48.000Hz");
				else
					sprintf(audio->vbr_source, ">48.000Hz");
			}

			if (vbr_len >= 176 + 1)
				audio->vbr_minimum_bitrate = vbr_win[176];

			if (vbr_len >= 155 + 1)
				audio->vbr_quality = vbr_win[155];

			if (vbr_len >= 156 + 9) {
				memcpy(audio->vbr_version_string, vbr_win + 156, 9);
				audio->vbr_version_string[9] = 0;
				for (t1 = 8; t1 >= 0; t1--) {
					if ((unsigned char)audio->vbr_version_string[t1] > 32) {
						break;
					}
					audio->vbr_version_string[t1] = 0;
				}
			} else {
				audio->vbr_version_string[0] = 0;
			}

			audio->is_vbr = 1;
			if (memcmp(audio->vbr_version_string, "LAME", 4) == 0) {
				if (vbr_len >= 182 + 2) {
					memcpy(vbr_header, vbr_win + 182, 2);
					snprintf(audio->vbr_preset, sizeof(audio->vbr_preset), "%s", get_preset((char *)vbr_header));
				}

				if (audio->vbr_version_string[4] == 32)
					audio->vbr_version_string[4] = 0;

				/* strcpy(audio->bitrate, "VBR"); */
			} else {
				strcpy(audio->vbr_version_string, "Not LAME");
			}

		} else {
			audio->is_vbr = 0;
			strcpy(audio->vbr_version_string, "NA");
		}

		if (memcmp(fraunhofer_header, "VBRI", 4) == 0) {
			strcpy(audio->vbr_version_string, "FHG");
		}
	}

	close(fd);

	/* Get ID3 info and avg bitrate if VBR, skipping ID3v2 header */
	get_mp3_info_at(f, audio, (off_t)audio_header_start);
	/* map genre id to string */
	if (audio->id3_genre_id > genre_count - 1) {
		audio->id3_genre_id = genre_count - 1;
	}
	audio->id3_genre = genre_s[audio->id3_genre_id];

	d_log("multimedia.c: get_mpeg_audio_info() - values: id3_artist: %s, id3_title: %s, id3_album: %s, id3_year: %s, bitrate: %s, samplingrate: %s\n",
			audio->id3_artist, audio->id3_title, audio->id3_album, audio->id3_year, audio->bitrate, audio->samplingrate);
	d_log("multimedia.c: get_mpeg_audio_info() - values: id3_genre: %s, layer: %s, codec: %s, channelmode: %s, vbr_version_string: %s, vbr_preset: %s\n",
			audio->id3_genre, audio->layer, audio->codec, audio->channelmode, audio->vbr_version_string, audio->vbr_preset);
	d_log("multimedia.c: get_mpeg_audio_info() - values: is_vbr: %d, vbr_oldnew: %d, vbr_quality: %d, vbr_minimum_bitrate: %d, vbr_noiseshaping: %d\n",
			audio->is_vbr, audio->vbr_oldnew, audio->vbr_quality, audio->vbr_minimum_bitrate, audio->vbr_noiseshaping);
	d_log("multimedia.c: get_mpeg_audio_info() - values: vbr_stereo_mode: %s, vbr_unwise: %s, vbr_source: %s\n", audio->vbr_stereo_mode, audio->vbr_unwise, audio->vbr_source);
}

/*
 * First Version: 2011.01.30	io
 * Last update	: 2017.06.15	Sked
 * Description	: Reads FLAC header from file and stores info to 'audio'.
 */
#ifdef HAVE_FLAC_HEADERS
void
get_flac_audio_info(char *f, struct audio *audio)
{
	int fd;
	FLAC__StreamMetadata *temp_meta = NULL; /* union that holds all vorbis meta data */

	d_log("multimedia.c: get_flac_audio_info() - starting: %s\n", f);

	fd = open(f, O_RDONLY);
	if (fd < 0) {
		d_log("multimedia.c: get_flac_audio_info() - could not open file '%s': %s\n", f, strerror(errno));
		return;
	}

	if (FLAC__metadata_get_tags(f, &temp_meta) && temp_meta != NULL) {
		FLAC__uint32 i, j, k = 0;
		const FLAC__byte *vstr = temp_meta->data.vorbis_comment.vendor_string.entry;
		FLAC__uint32 vlen = temp_meta->data.vorbis_comment.vendor_string.length;

		d_log("multimedia.c: get_flac_audio_info() - read metadata -- vendor string length: %u, string: %s\n",
		      (unsigned int)vlen, vstr ? (const char *)vstr : "");
		if (vstr != NULL && vlen > 0) {
			if (vlen >= 17 && !strncmp((const char *)vstr, "reference libFLAC", 17))
				k = 10;
			for (i = 0; i < sizeof(audio->vbr_version_string) - 1 && i + k < vlen; ++i)
				audio->vbr_version_string[i] = (char)vstr[i + k];
			audio->vbr_version_string[i] = '\0';
		}

		for (i = 0; i < temp_meta->data.vorbis_comment.num_comments; ++i) {
			const FLAC__byte *entry = temp_meta->data.vorbis_comment.comments[i].entry;
			FLAC__uint32 clen = temp_meta->data.vorbis_comment.comments[i].length;
			FLAC__uint32 val_len;

			if (entry == NULL || clen == 0)
				continue;
			d_log("multimedia.c: get_flac_audio_info() - comment #%u: length = %u, data = %s\n",
			      (unsigned int)i, (unsigned int)clen, (const char *)entry);

			j = 0;
			while (j < clen && entry[j] != '=')
				++j;
			if (j == 0 || j >= clen) {
				d_log("multimedia.c: get_flac_audio_info() - Malformed comment (no '='): %s\n", (const char *)entry);
				continue;
			}
			val_len = clen - (j + 1);

			if (j == 6 && !strncasecmp((const char *)entry, "ARTIST", 6)) {
				if (val_len > 0 && entry[j + 1] != '\0') {
					for (k = 0; k < sizeof(audio->id3_artist) - 1 && k < val_len && entry[j + 1 + k] != '\0'; ++k)
						audio->id3_artist[k] = (char)entry[j + 1 + k];
					audio->id3_artist[k] = '\0';
				}
			} else if (j == 5 && !strncasecmp((const char *)entry, "TITLE", 5)) {
				if (val_len > 0 && entry[j + 1] != '\0') {
					for (k = 0; k < sizeof(audio->id3_title) - 1 && k < val_len && entry[j + 1 + k] != '\0'; ++k)
						audio->id3_title[k] = (char)entry[j + 1 + k];
					audio->id3_title[k] = '\0';
				}
			} else if (j == 5 && !strncasecmp((const char *)entry, "ALBUM", 5)) {
				if (val_len > 0 && entry[j + 1] != '\0') {
					for (k = 0; k < sizeof(audio->id3_album) - 1 && k < val_len && entry[j + 1 + k] != '\0'; ++k)
						audio->id3_album[k] = (char)entry[j + 1 + k];
					audio->id3_album[k] = '\0';
				}
			} else if (j == 4 && !strncasecmp((const char *)entry, "DATE", 4)) {
				if (val_len > 0 && entry[j + 1] != '\0') {
					for (k = 0; k < 4 && k < val_len && entry[j + 1 + k] != '\0'; ++k)
						audio->id3_year[k] = (char)entry[j + 1 + k];
					audio->id3_year[k] = '\0';
				}
			} else if (j == 5 && !strncasecmp((const char *)entry, "GENRE", 5)) {
				if (val_len > 0 && entry[j + 1] != '\0') {
					char genre_buf[NAME_MAX];
					for (k = 0; k < sizeof(genre_buf) - 1 && k < val_len && entry[j + 1 + k] != '\0'; ++k)
						genre_buf[k] = (char)entry[j + 1 + k];
					genre_buf[k] = '\0';
					safe_genre(genre_buf);
					k = 0;
					while (k < (FLAC__uint32)(genre_count - 1) && strcmp(genre_buf, genre_s[k]))
						++k;
					audio->id3_genre = genre_s[k];
				}
			} else
				d_log("multimedia.c: get_flac_audio_info() - Nonindexed tag found: %s\n", (const char *)entry);
		}

		d_log("multimedia.c: get_flac_audio_info() - TAG audio info: --- artist: %s, album: %s, title: %s, year: %s, genre: %s\n", audio->id3_artist, audio->id3_album, audio->id3_title, audio->id3_year, audio->id3_genre);

	} else
		d_log("multimedia.c: get_flac_audio_info() - failed getting comment meta data\n");

	if (temp_meta != NULL) {
		FLAC__metadata_object_delete(temp_meta);
		temp_meta = NULL;
	}
	temp_meta = FLAC__metadata_object_new(FLAC__METADATA_TYPE_STREAMINFO);

	/* now get technical info */
	if (temp_meta != NULL && FLAC__metadata_get_streaminfo(f, temp_meta)) {
		struct stat st;

		st.st_size = 0;
		snprintf(audio->samplingrate, sizeof audio->samplingrate, "%u", (unsigned int)temp_meta->data.stream_info.sample_rate);

		if (temp_meta->data.stream_info.channels < 9)
			audio->channelmode = flac_chanmode_s[temp_meta->data.stream_info.channels];

		/* bitrate = (filesize in bits / duration in seconds) -> bps
		 * duration = total samples / samplerate in Hz -> s
		 * --> bitrate = (filesize in bytes * samplerate in Hz)/(125 * total samples) -> kbps
		 */
		if (fstat(fd, &st) == 0 && st.st_size > 0 && temp_meta->data.stream_info.total_samples > 0) {
			unsigned long long num = (unsigned long long)st.st_size * (unsigned long long)temp_meta->data.stream_info.sample_rate;
			unsigned long long den = 125ULL * (unsigned long long)temp_meta->data.stream_info.total_samples;
			if (den > 0)
				snprintf(audio->bitrate, sizeof audio->bitrate, "%llu", num / den);
		}

		d_log("multimedia.c: get_flac_audio_info() - stream info: %u Hz, %u channel(s), %u bits per sample, %llu total samples\n",
		      (unsigned int)temp_meta->data.stream_info.sample_rate,
		      (unsigned int)temp_meta->data.stream_info.channels,
		      (unsigned int)temp_meta->data.stream_info.bits_per_sample,
		      (unsigned long long)temp_meta->data.stream_info.total_samples);
		d_log("multimedia.c: get_flac_audio_info() - filesize: %lld, bitrate: %s\n", (long long)st.st_size, audio->bitrate);

	} else
		d_log("multimedia.c: get_flac_audio_info() - failed getting stream meta data\n");

	if (temp_meta != NULL)
		FLAC__metadata_object_delete(temp_meta);

	close(fd);

	d_log("multimedia.c: get_flac_audio_info() - values: id3_artist: %s, id3_title: %s, id3_album: %s, id3_year: %s, bitrate: %s, samplingrate: %s\n",
			audio->id3_artist, audio->id3_title, audio->id3_album, audio->id3_year, audio->bitrate, audio->samplingrate);
	d_log("multimedia.c: get_flac_audio_info() - values: id3_genre: %s, layer: %s, codec: %s, channelmode: %s, vbr_version_string: %s, vbr_preset: %s\n",
			audio->id3_genre, audio->layer, audio->codec, audio->channelmode, audio->vbr_version_string, audio->vbr_preset);
	d_log("multimedia.c: get_flac_audio_info() - values: is_vbr: %d, vbr_oldnew: %d, vbr_quality: %d, vbr_minimum_bitrate: %d, vbr_noiseshaping: %d\n",
			audio->is_vbr, audio->vbr_oldnew, audio->vbr_quality, audio->vbr_minimum_bitrate, audio->vbr_noiseshaping);
	d_log("multimedia.c: get_flac_audio_info() - values: vbr_stereo_mode: %s, vbr_unwise: %s, vbr_source: %s\n", audio->vbr_stereo_mode, audio->vbr_unwise, audio->vbr_source);
}
#endif

/*
 * First Version: 2011.12.09	Sked
 * Description: substitute any '/' char which is unsafe to use in dirnames
 *		by the '_' char, and return the given genre, this way it can
 *		easily be used in other functions arguments
 */
char *
safe_genre(char *genre)
{
	int i = 0;

	while (genre[i]) {
		if (genre[i] == '/')
			genre[i] = '_';
		++i;
	}

	return genre;
}

const unsigned char *fourcc(FOURCC tag)
{
	static unsigned char buf[5];
	int i;

	buf[0] = tag & 255;
	buf[1] = (tag >> 8) & 255;
	buf[2] = (tag >> 16) & 255;
	buf[3] = (tag >> 24) & 255;
	buf[4] = 0;

	for (i = 0; i < 4; i++)
		if (buf[i] < 32 || buf[i] > 127)
			buf[i] = '?';

	return buf;
}

void avierror(const char *s)
{
	fprintf(stderr, "%s\n", s);
	exit(1);
}

DWORD get32(FILE *f)
{
	DWORD result;
	
	if (fread(&result, sizeof(DWORD), 1, f) != 1) {
		d_log("avinfo: Premature end of file.\n");
		result=0;
	}
	return result;
}

WORD get16(FILE *f)
{
	WORD result;
	
	if (fread(&result, sizeof(WORD), 1, f) != 1) {
		d_log("avinfo: Premature end of file.\n");
		result=0;
	}
	return result;
}

static uint16_t
rd_be16(const unsigned char *p)
{
	return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t
rd_be32(const unsigned char *p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
	       ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static uint64_t
rd_be64(const unsigned char *p)
{
	return ((uint64_t)rd_be32(p) << 32) | (uint64_t)rd_be32(p + 4);
}

static double
rd_be_float(const unsigned char *p, size_t len)
{
	if (len == 4) {
		uint32_t u = rd_be32(p);
		float f;
		memcpy(&f, &u, sizeof(f));
		return (double)f;
	}
	if (len == 8) {
		uint64_t u = rd_be64(p);
		double d;
		memcpy(&d, &u, sizeof(d));
		return d;
	}
	return 0.0;
}

static uint64_t
rd_be_uint(const unsigned char *p, size_t len)
{
	uint64_t v = 0;
	size_t i;

	if (len > 8)
		return 0;
	for (i = 0; i < len; i++)
		v = (v << 8) | (uint64_t)p[i];
	return v;
}

static void
sanitize_tag4(char out[5], const unsigned char in[4])
{
	int i;
	for (i = 0; i < 4; i++)
		out[i] = (in[i] >= 32 && in[i] < 127 && in[i] != '"') ? (char)in[i] : '?';
	out[4] = '\0';
}

static void
commit_video_info(struct VIDEO *vinfo, int width, int height, double fps,
                  unsigned long hz, int ch, const char *vids_long,
                  const char *vids_short, const char *auds_long,
                  const char *auds_short)
{
	char buf[1024];
	double aspect = (height > 0) ? ((double)width / (double)height) : 0.0;

	if (hz || ch || (auds_short && auds_short[0]))
		snprintf(buf, sizeof(buf),
			"Video: %dx%d (%.2f), %.3f fps, %s [%s] - "
			"Audio: %luHz, %dch, %s [%s]",
			width, height, aspect, fps, vids_long, vids_short,
			hz, ch, auds_long, auds_short);
	else
		snprintf(buf, sizeof(buf),
			"Video: %dx%d (%.2f), %.3f fps, %s [%s] - "
			"No audio",
			width, height, aspect, fps, vids_long, vids_short);
	d_log("avinfo: %s\n", buf);

	memset(vinfo, 0, sizeof(*vinfo));
	vinfo->width = width;
	vinfo->height = height;
	vinfo->fps = fps;
	vinfo->hz = (long)hz;
	vinfo->ch = ch;
	snprintf(vinfo->vids, sizeof(vinfo->vids), "%s", vids_long);
	snprintf(vinfo->fourcc, sizeof(vinfo->fourcc), "%s", vids_short);
	snprintf(vinfo->audio, sizeof(vinfo->audio), "%s", auds_long);
	snprintf(vinfo->audiotype, sizeof(vinfo->audiotype), "%s", auds_short);
}

/* --- Matroska / WebM (EBML) fast header parser --- */

static size_t
ebml_read_id(const unsigned char *buf, size_t avail, uint32_t *id_out)
{
	unsigned char b0;
	size_t len, i;
	uint32_t v;

	if (avail == 0)
		return 0;
	b0 = buf[0];
	if (b0 & 0x80)
		len = 1;
	else if (b0 & 0x40)
		len = 2;
	else if (b0 & 0x20)
		len = 3;
	else if (b0 & 0x10)
		len = 4;
	else
		return 0;
	if (avail < len)
		return 0;
	v = 0;
	for (i = 0; i < len; i++)
		v = (v << 8) | (uint32_t)buf[i];
	*id_out = v;
	return len;
}

static size_t
ebml_read_size(const unsigned char *buf, size_t avail, uint64_t *size_out, int *unknown_out)
{
	unsigned char b0;
	size_t len = 0, i;
	uint64_t v, mask, all_ones;

	if (avail == 0)
		return 0;
	b0 = buf[0];
	for (i = 0; i < 8; i++) {
		if (b0 & (unsigned char)(0x80U >> i)) {
			len = i + 1;
			break;
		}
	}
	if (len == 0 || avail < len)
		return 0;
	mask = (1ULL << (8 - len)) - 1ULL;
	v = (uint64_t)b0 & mask;
	for (i = 1; i < len; i++)
		v = (v << 8) | (uint64_t)buf[i];
	all_ones = (1ULL << (7 * len)) - 1ULL;
	if (unknown_out)
		*unknown_out = (v == all_ones);
	*size_out = v;
	return len;
}

static void
mkv_map_video_codec(const char *cid, const unsigned char *priv, size_t priv_len,
                    const char **long_out, char short_out[15])
{
	int i;

	*long_out = "Unknown codec";
	short_out[0] = '\0';

	if (!strcmp(cid, "V_MPEG4/ISO/AVC")) {
		*long_out = "H.264/AVC";
		snprintf(short_out, 15, "H264");
	} else if (!strcmp(cid, "V_MPEGH/ISO/HEVC")) {
		*long_out = "H.265/HEVC";
		snprintf(short_out, 15, "HEVC");
	} else if (!strcmp(cid, "V_AV1")) {
		*long_out = "AV1";
		snprintf(short_out, 15, "AV01");
	} else if (!strcmp(cid, "V_VP9")) {
		*long_out = "VP9";
		snprintf(short_out, 15, "VP09");
	} else if (!strcmp(cid, "V_VP8")) {
		*long_out = "VP8";
		snprintf(short_out, 15, "VP08");
	} else if (!strcmp(cid, "V_MPEG2")) {
		*long_out = "MPEG-2";
		snprintf(short_out, 15, "MPG2");
	} else if (!strcmp(cid, "V_MPEG1")) {
		*long_out = "MPEG-1";
		snprintf(short_out, 15, "MPG1");
	} else if (!strncmp(cid, "V_MPEG4/ISO/", 12)) {
		*long_out = "MPEG-4";
		snprintf(short_out, 15, "MP4V");
	} else if (!strcmp(cid, "V_MS/VFW/FOURCC") && priv && priv_len >= 20) {
		char tag[5];
		sanitize_tag4(tag, priv + 16);
		snprintf(short_out, 15, "%s", tag);
		for (i = 0; video_formats[i].tag; i++) {
			if (!strcasecmp(video_formats[i].tag, tag)) {
				*long_out = video_formats[i].descr;
				break;
			}
		}
	} else if (cid[0]) {
		const char *s = (!strncmp(cid, "V_", 2)) ? cid + 2 : cid;
		snprintf(short_out, 15, "%s", s);
	}
}

static void
mkv_map_audio_codec(const char *cid, const char **long_out, char short_out[30])
{
	*long_out = "Unknown codec";
	short_out[0] = '\0';

	if (!strncmp(cid, "A_AAC", 5)) {
		*long_out = "AAC";
		snprintf(short_out, 30, "AAC");
	} else if (!strcmp(cid, "A_AC3")) {
		*long_out = "Dolby AC3";
		snprintf(short_out, 30, "AC3");
	} else if (!strcmp(cid, "A_EAC3")) {
		*long_out = "Dolby Digital Plus (E-AC-3)";
		snprintf(short_out, 30, "EAC3");
	} else if (!strncmp(cid, "A_DTS", 5)) {
		*long_out = "DTS";
		snprintf(short_out, 30, "DTS");
	} else if (!strcmp(cid, "A_TRUEHD")) {
		*long_out = "Dolby TrueHD";
		snprintf(short_out, 30, "TRUEHD");
	} else if (!strcmp(cid, "A_FLAC")) {
		*long_out = "FLAC";
		snprintf(short_out, 30, "FLAC");
	} else if (!strcmp(cid, "A_OPUS")) {
		*long_out = "Opus";
		snprintf(short_out, 30, "OPUS");
	} else if (!strcmp(cid, "A_VORBIS")) {
		*long_out = "Vorbis";
		snprintf(short_out, 30, "VORBIS");
	} else if (!strcmp(cid, "A_MPEG/L3")) {
		*long_out = "MPEG Layer 3";
		snprintf(short_out, 30, "MP3");
	} else if (!strcmp(cid, "A_MPEG/L2")) {
		*long_out = "MPEG Layer 2";
		snprintf(short_out, 30, "MP2");
	} else if (!strncmp(cid, "A_PCM/", 6)) {
		*long_out = "PCM";
		snprintf(short_out, 30, "PCM");
	} else if (cid[0]) {
		const char *s = (!strncmp(cid, "A_", 2)) ? cid + 2 : cid;
		snprintf(short_out, 30, "%s", s);
	}
}

struct mkv_state {
	int		have_video;
	int		have_audio;
	int		width;
	int		height;
	double		fps;
	const char     *vids_long;
	char		vids_short[15];
	unsigned long	hz;
	int		ch;
	const char     *auds_long;
	char		auds_short[30];
};

static void
mkv_parse_tracks_buf(const unsigned char *buf, size_t len, struct mkv_state *ms)
{
	size_t pos = 0;
	int elems = 0;

	while (pos < len && elems++ < 512 && !(ms->have_video && ms->have_audio)) {
		uint32_t id = 0;
		uint64_t sz = 0;
		int unk = 0;
		size_t n1, n2, end;

		n1 = ebml_read_id(buf + pos, len - pos, &id);
		if (!n1)
			break;
		pos += n1;
		n2 = ebml_read_size(buf + pos, len - pos, &sz, &unk);
		if (!n2)
			break;
		pos += n2;
		if (unk || sz > (uint64_t)(len - pos))
			end = len;
		else
			end = pos + (size_t)sz;

		if (id == 0xAEU) { /* TrackEntry */
			uint64_t ttype = 0, def_dur = 0;
			int w = 0, h = 0, ch = 0, has_audio_blk = 0;
			unsigned long hz = 0;
			char cid[64];
			const unsigned char *priv = NULL;
			size_t priv_len = 0;
			size_t tp = pos;
			int sub = 0;

			cid[0] = '\0';
			while (tp < end && sub++ < 256) {
				uint32_t sid = 0;
				uint64_t ssz = 0;
				int sunk = 0;
				size_t sn1, sn2, send;

				sn1 = ebml_read_id(buf + tp, end - tp, &sid);
				if (!sn1)
					break;
				tp += sn1;
				sn2 = ebml_read_size(buf + tp, end - tp, &ssz, &sunk);
				if (!sn2)
					break;
				tp += sn2;
				if (sunk || ssz > (uint64_t)(end - tp))
					send = end;
				else
					send = tp + (size_t)ssz;

				if (sid == 0x83U) { /* TrackType */
					ttype = rd_be_uint(buf + tp, send - tp);
				} else if (sid == 0x86U) { /* CodecID */
					size_t cl = send - tp, ci;
					if (cl >= sizeof(cid))
						cl = sizeof(cid) - 1;
					for (ci = 0; ci < cl; ci++) {
						unsigned char c = buf[tp + ci];
						cid[ci] = (c >= 32 && c < 127 && c != '"') ? (char)c : '?';
					}
					cid[cl] = '\0';
				} else if (sid == 0x23E383U) { /* DefaultDuration (ns) */
					def_dur = rd_be_uint(buf + tp, send - tp);
				} else if (sid == 0x63A2U) { /* CodecPrivate */
					priv = buf + tp;
					priv_len = send - tp;
				} else if (sid == 0xE0U) { /* Video */
					size_t vp = tp;
					int vsub = 0;
					while (vp < send && vsub++ < 64) {
						uint32_t vid = 0;
						uint64_t vsz = 0;
						int vunk = 0;
						size_t vn1 = ebml_read_id(buf + vp, send - vp, &vid);
						size_t vn2, vend;
						if (!vn1)
							break;
						vp += vn1;
						vn2 = ebml_read_size(buf + vp, send - vp, &vsz, &vunk);
						if (!vn2)
							break;
						vp += vn2;
						vend = (vunk || vsz > (uint64_t)(send - vp)) ? send : (vp + (size_t)vsz);
						if (vid == 0xB0U) { /* PixelWidth */
							uint64_t v = rd_be_uint(buf + vp, vend - vp);
							if (v <= 65535U)
								w = (int)v;
						} else if (vid == 0xBAU) { /* PixelHeight */
							uint64_t v = rd_be_uint(buf + vp, vend - vp);
							if (v <= 65535U)
								h = (int)v;
						}
						vp = vend;
					}
				} else if (sid == 0xE1U) { /* Audio */
					size_t ap = tp;
					int asub = 0;
					has_audio_blk = 1;
					ch = 1; /* Matroska default Channels = 1 */
					hz = 8000; /* Matroska default SamplingFrequency = 8000 */
					while (ap < send && asub++ < 64) {
						uint32_t aid = 0;
						uint64_t asz = 0;
						int aunk = 0;
						size_t an1 = ebml_read_id(buf + ap, send - ap, &aid);
						size_t an2, aend;
						if (!an1)
							break;
						ap += an1;
						an2 = ebml_read_size(buf + ap, send - ap, &asz, &aunk);
						if (!an2)
							break;
						ap += an2;
						aend = (aunk || asz > (uint64_t)(send - ap)) ? send : (ap + (size_t)asz);
						if (aid == 0xB5U) { /* SamplingFrequency */
							double sf = rd_be_float(buf + ap, aend - ap);
							if (sf > 0.0 && sf <= 1000000.0)
								hz = (unsigned long)(sf + 0.5);
						} else if (aid == 0x9FU) { /* Channels */
							uint64_t v = rd_be_uint(buf + ap, aend - ap);
							if (v > 0 && v <= 64U)
								ch = (int)v;
						}
						ap = aend;
					}
				}
				tp = send;
			}

			if (ttype == 1 && !ms->have_video && w > 0 && h > 0) {
				ms->have_video = 1;
				ms->width = w;
				ms->height = h;
				ms->fps = (def_dur > 0) ? (1000000000.0 / (double)def_dur) : 0.0;
				mkv_map_video_codec(cid, priv, priv_len, &ms->vids_long, ms->vids_short);
			} else if (ttype == 2 && !ms->have_audio) {
				ms->have_audio = 1;
				ms->hz = has_audio_blk ? hz : 0;
				ms->ch = has_audio_blk ? ch : 0;
				mkv_map_audio_codec(cid, &ms->auds_long, ms->auds_short);
			}
		}
		pos = end;
	}
}

static void
mkv_parse_seekhead_buf(const unsigned char *buf, size_t len, uint64_t seg_data_start,
                       uint64_t file_size, uint64_t *tracks_off_out)
{
	size_t pos = 0;
	int elems = 0;

	while (pos < len && elems++ < 128) {
		uint32_t id = 0;
		uint64_t sz = 0;
		int unk = 0;
		size_t n1, n2, end;

		n1 = ebml_read_id(buf + pos, len - pos, &id);
		if (!n1)
			break;
		pos += n1;
		n2 = ebml_read_size(buf + pos, len - pos, &sz, &unk);
		if (!n2)
			break;
		pos += n2;
		end = (unk || sz > (uint64_t)(len - pos)) ? len : (pos + (size_t)sz);

		if (id == 0x4DBBU) { /* Seek */
			uint32_t target_id = 0;
			uint64_t target_pos = 0;
			int have_id = 0, have_pos = 0;
			size_t sp = pos;
			int sub = 0;

			while (sp < end && sub++ < 16) {
				uint32_t sid = 0;
				uint64_t ssz = 0;
				int sunk = 0;
				size_t sn1 = ebml_read_id(buf + sp, end - sp, &sid);
				size_t sn2, send;
				if (!sn1)
					break;
				sp += sn1;
				sn2 = ebml_read_size(buf + sp, end - sp, &ssz, &sunk);
				if (!sn2)
					break;
				sp += sn2;
				send = (sunk || ssz > (uint64_t)(end - sp)) ? end : (sp + (size_t)ssz);
				if (sid == 0x53ABU && send - sp <= 4) { /* SeekID */
					target_id = (uint32_t)rd_be_uint(buf + sp, send - sp);
					have_id = 1;
				} else if (sid == 0x53ACU && send - sp <= 8) { /* SeekPosition */
					target_pos = rd_be_uint(buf + sp, send - sp);
					have_pos = 1;
				}
				sp = send;
			}
			if (have_id && have_pos && target_id == 0x1654AE6BU &&
			    target_pos <= file_size - seg_data_start) {
				*tracks_off_out = seg_data_start + target_pos;
				return;
			}
		}
		pos = end;
	}
}

static int
parse_mkv(FILE *f, off_t fsize, struct VIDEO *vinfo)
{
	unsigned char buf[32768];
	size_t nread, pos = 0;
	uint64_t file_size = (fsize > 0) ? (uint64_t)fsize : 0ULL;
	uint64_t cur_off, seg_end, seg_data_start = 0, tracks_seek_off = 0;
	struct mkv_state ms;
	int elems = 0, refills = 0;

	if (file_size < 12 || fseeko(f, 0, SEEK_SET) != 0)
		return 1;
	nread = fread(buf, 1, sizeof(buf), f);
	if (nread < 12)
		return 1;

	memset(&ms, 0, sizeof(ms));
	ms.vids_long = "Unknown codec";
	ms.auds_long = "Unknown codec";

	/* Skip EBML header and enter Segment */
	{
		uint32_t id = 0;
		uint64_t sz = 0;
		int unk = 0;
		size_t n1 = ebml_read_id(buf, nread, &id);
		size_t n2;

		if (!n1 || id != 0x1A45DFA3U)
			return 2;
		n2 = ebml_read_size(buf + n1, nread - n1, &sz, &unk);
		if (!n2 || unk || sz > file_size || n1 + n2 + sz > file_size)
			return 2;
		cur_off = (uint64_t)(n1 + n2) + sz;
	}

	/* Locate Segment (0x18538067) */
	if (cur_off + 12 > (uint64_t)nread) {
		if (fseeko(f, (off_t)cur_off, SEEK_SET) != 0)
			return 1;
		nread = fread(buf, 1, sizeof(buf), f);
		pos = 0;
	} else {
		pos = (size_t)cur_off;
	}
	{
		uint32_t id = 0;
		uint64_t sz = 0;
		int unk = 0;
		size_t n1 = ebml_read_id(buf + pos, nread - pos, &id);
		size_t n2;

		if (!n1 || id != 0x18538067U)
			return 2;
		n2 = ebml_read_size(buf + pos + n1, nread - pos - n1, &sz, &unk);
		if (!n2)
			return 2;
		pos += n1 + n2;
		seg_data_start = cur_off + (uint64_t)(n1 + n2);
		seg_end = (unk || sz > file_size - seg_data_start) ? file_size : (seg_data_start + sz);
		cur_off = seg_data_start;
	}

	/* Walk Segment top-level elements; stop at Tracks or Cluster */
	{
		uint64_t win_base = seg_data_start - (uint64_t)pos;
		while (cur_off < seg_end && elems++ < 256) {
			uint32_t id = 0;
			uint64_t sz = 0;
			int unk = 0;
			size_t n1, n2;
			uint64_t payload_off, next_off;

			if (cur_off < win_base || cur_off + 12 > win_base + (uint64_t)nread) {
				if (++refills > 32 || fseeko(f, (off_t)cur_off, SEEK_SET) != 0)
					break;
				nread = fread(buf, 1, sizeof(buf), f);
				win_base = cur_off;
				if (nread < 2)
					break;
			}
			pos = (size_t)(cur_off - win_base);
			n1 = ebml_read_id(buf + pos, nread - pos, &id);
			if (!n1)
				break;
			n2 = ebml_read_size(buf + pos + n1, nread - pos - n1, &sz, &unk);
			if (!n2)
				break;
			payload_off = cur_off + (uint64_t)(n1 + n2);
			if (unk || sz > seg_end - payload_off)
				next_off = seg_end;
			else
				next_off = payload_off + sz;

			if (id == 0x1F43B675U) /* Cluster: stop scanning */
				break;

			if (id == 0x114D9B74U || id == 0x1654AE6BU) { /* SeekHead or Tracks */
				uint64_t want = next_off - payload_off;
				if (want > sizeof(buf))
					want = sizeof(buf);
				if (payload_off < win_base || payload_off + want > win_base + (uint64_t)nread) {
					if (++refills > 32 || fseeko(f, (off_t)payload_off, SEEK_SET) != 0)
						break;
					nread = fread(buf, 1, sizeof(buf), f);
					win_base = payload_off;
					if (want > (uint64_t)nread)
						want = (uint64_t)nread;
				}
				if (id == 0x114D9B74U) {
					mkv_parse_seekhead_buf(buf + (size_t)(payload_off - win_base),
					                       (size_t)want, seg_data_start, file_size,
					                       &tracks_seek_off);
				} else {
					mkv_parse_tracks_buf(buf + (size_t)(payload_off - win_base),
					                     (size_t)want, &ms);
					break;
				}
			}

			if (next_off <= cur_off)
				break;
			cur_off = next_off;
		}
	}

	/* Fallback: Tracks at end of file referenced by SeekHead */
	if (!ms.have_video && tracks_seek_off > 0 && tracks_seek_off < file_size) {
		if (fseeko(f, (off_t)tracks_seek_off, SEEK_SET) == 0) {
			nread = fread(buf, 1, sizeof(buf), f);
			if (nread >= 6) {
				uint32_t id = 0;
				uint64_t sz = 0;
				int unk = 0;
				size_t n1 = ebml_read_id(buf, nread, &id);
				size_t n2 = n1 ? ebml_read_size(buf + n1, nread - n1, &sz, &unk) : 0;
				if (n1 && n2 && id == 0x1654AE6BU) {
					size_t avail = nread - (n1 + n2);
					size_t tlen = (unk || sz > (uint64_t)avail) ? avail : (size_t)sz;
					mkv_parse_tracks_buf(buf + n1 + n2, tlen, &ms);
				}
			}
		}
	}

	if (!ms.have_video)
		return 2;

	commit_video_info(vinfo, ms.width, ms.height, ms.fps, ms.hz, ms.ch,
	                  ms.vids_long, ms.vids_short, ms.auds_long, ms.auds_short);
	return 0;
}

/* --- MP4 / MOV (ISO BMFF) fast header parser --- */

static int
is_mp4_header(const unsigned char hdr[12])
{
	uint32_t sz = rd_be32(hdr);
	if (sz != 0 && sz != 1 && sz < 8)
		return 0;
	return (!memcmp(hdr + 4, "ftyp", 4) ||
	        !memcmp(hdr + 4, "moov", 4) ||
	        !memcmp(hdr + 4, "mdat", 4) ||
	        !memcmp(hdr + 4, "free", 4) ||
	        !memcmp(hdr + 4, "skip", 4) ||
	        !memcmp(hdr + 4, "wide", 4) ||
	        !memcmp(hdr + 4, "pnot", 4));
}

static int
mp4_read_box(FILE *f, uint64_t pos, uint64_t parent_end,
             char type_out[4], uint64_t *payload_out, uint64_t *next_out)
{
	unsigned char h[16];
	uint64_t bsize, hlen;

	if (pos >= parent_end || parent_end - pos < 8)
		return 0;
	if (fseeko(f, (off_t)pos, SEEK_SET) != 0)
		return 0;
	if (fread(h, 1, 8, f) != 8)
		return 0;
	bsize = (uint64_t)rd_be32(h);
	memcpy(type_out, h + 4, 4);
	hlen = 8;
	if (bsize == 1) {
		if (parent_end - pos < 16 || fread(h + 8, 1, 8, f) != 8)
			return 0;
		bsize = rd_be64(h + 8);
		hlen = 16;
		if (bsize < 16)
			return 0;
	} else if (bsize == 0) {
		bsize = parent_end - pos;
	} else if (bsize < 8) {
		return 0;
	}
	if (bsize > parent_end - pos)
		return 0;
	*payload_out = pos + hlen;
	*next_out = pos + bsize;
	return 1;
}

static void
mp4_map_video_codec(const char tag[5], const char **long_out, char short_out[15])
{
	int i;

	*long_out = "Unknown codec";
	snprintf(short_out, 15, "%s", tag);

	if (!strcmp(tag, "avc1") || !strcmp(tag, "avc3") ||
	    !strcmp(tag, "avc2") || !strcmp(tag, "avc4")) {
		*long_out = "H.264/AVC";
		snprintf(short_out, 15, "H264");
	} else if (!strcmp(tag, "hvc1") || !strcmp(tag, "hev1")) {
		*long_out = "H.265/HEVC";
		snprintf(short_out, 15, "HEVC");
	} else if (!strcmp(tag, "av01")) {
		*long_out = "AV1";
		snprintf(short_out, 15, "AV01");
	} else if (!strcmp(tag, "vp09")) {
		*long_out = "VP9";
		snprintf(short_out, 15, "VP09");
	} else if (!strcmp(tag, "vp08")) {
		*long_out = "VP8";
		snprintf(short_out, 15, "VP08");
	} else if (!strcmp(tag, "mp4v")) {
		*long_out = "MPEG-4";
		snprintf(short_out, 15, "MP4V");
	} else {
		for (i = 0; video_formats[i].tag; i++) {
			if (!strcasecmp(video_formats[i].tag, tag)) {
				*long_out = video_formats[i].descr;
				break;
			}
		}
	}
}

static void
mp4_map_audio_codec(const char tag[5], const char **long_out, char short_out[30])
{
	*long_out = "Unknown codec";
	snprintf(short_out, 30, "%s", tag);

	if (!strcmp(tag, "mp4a")) {
		*long_out = "AAC";
		snprintf(short_out, 30, "AAC");
	} else if (!strcmp(tag, "ac-3")) {
		*long_out = "Dolby AC3";
		snprintf(short_out, 30, "AC3");
	} else if (!strcmp(tag, "ec-3")) {
		*long_out = "Dolby Digital Plus (E-AC-3)";
		snprintf(short_out, 30, "EAC3");
	} else if (!strcmp(tag, "Opus")) {
		*long_out = "Opus";
		snprintf(short_out, 30, "OPUS");
	} else if (!strcmp(tag, "fLaC")) {
		*long_out = "FLAC";
		snprintf(short_out, 30, "FLAC");
	} else if (!strcmp(tag, "mlpa")) {
		*long_out = "Dolby TrueHD";
		snprintf(short_out, 30, "TRUEHD");
	} else if (!strcmp(tag, "dtsc") || !strcmp(tag, "dtsh") ||
	           !strcmp(tag, "dtse") || !strcmp(tag, "dtsl")) {
		*long_out = "DTS";
		snprintf(short_out, 30, "DTS");
	} else if (!strcmp(tag, ".mp3")) {
		*long_out = "MPEG Layer 3";
		snprintf(short_out, 30, "MP3");
	} else if (!strcmp(tag, "alac")) {
		*long_out = "ALAC";
		snprintf(short_out, 30, "ALAC");
	} else if (!strcmp(tag, "lpcm") || !strcmp(tag, "sowt") ||
	           !strcmp(tag, "twos") || !strcmp(tag, "raw ")) {
		*long_out = "PCM";
		snprintf(short_out, 30, "PCM");
	}
}

struct mp4_track {
	int		is_video;
	int		is_audio;
	uint32_t	timescale;
	int		width;
	int		height;
	unsigned long	hz;
	int		ch;
	char		codec4[5];
	int		have_stsd;
	uint64_t	stts_samples;
	uint64_t	stts_delta;
};

static void
mp4_parse_stbl(FILE *f, uint64_t start, uint64_t end, struct mp4_track *tr)
{
	uint64_t pos = start;
	int boxes = 0;

	while (pos < end && boxes++ < 64) {
		char btype[4];
		uint64_t pay, next;

		if (!mp4_read_box(f, pos, end, btype, &pay, &next))
			break;
		if (!memcmp(btype, "stsd", 4)) {
			unsigned char sbuf[128];
			uint64_t plen = next - pay;
			size_t want = (plen < sizeof(sbuf)) ? (size_t)plen : sizeof(sbuf);
			if (want >= 44 && fread(sbuf, 1, want, f) == want) {
				uint32_t cnt = rd_be32(sbuf + 4);
				uint32_t esz = rd_be32(sbuf + 8);
				if (cnt >= 1 && esz >= 36) {
					const unsigned char *e = sbuf + 8;
					sanitize_tag4(tr->codec4, e + 4);
					tr->have_stsd = 1;
					/* VisualSampleEntry: width @ +32, height @ +34 */
					tr->width = (int)rd_be16(e + 32);
					tr->height = (int)rd_be16(e + 34);
					/* AudioSampleEntry: v0/v1 channels @ +24, sr 16.16 @ +32;
					 * QuickTime v2: sr double @ +40, channels BE32 @ +48 */
					if (rd_be16(e + 16) == 2 && esz >= 52 && want >= 60) {
						double sf = rd_be_float(e + 40, 8);
						uint32_t c2 = rd_be32(e + 48);
						tr->hz = (sf > 0.0 && sf <= 1000000.0) ? (unsigned long)(sf + 0.5) : 0;
						tr->ch = (c2 > 0 && c2 <= 64U) ? (int)c2 : 0;
					} else {
						uint16_t c0 = rd_be16(e + 24);
						uint32_t sr = rd_be32(e + 32);
						tr->ch = (c0 > 0 && c0 <= 64U) ? (int)c0 : 0;
						tr->hz = (unsigned long)(sr >> 16);
					}
				}
			}
		} else if (!memcmp(btype, "stts", 4)) {
			unsigned char tbuf[8 + 16 * 8];
			uint64_t plen = next - pay;
			size_t want = (plen < sizeof(tbuf)) ? (size_t)plen : sizeof(tbuf);
			if (want >= 16 && fread(tbuf, 1, want, f) == want) {
				uint32_t cnt = rd_be32(tbuf + 4);
				uint32_t max_e = (uint32_t)((want - 8) / 8);
				uint32_t i;
				if (cnt > max_e)
					cnt = max_e;
				for (i = 0; i < cnt; i++) {
					uint32_t sc = rd_be32(tbuf + 8 + i * 8);
					uint32_t sd = rd_be32(tbuf + 12 + i * 8);
					if (sc > 0 && sd > 0 &&
					    tr->stts_samples <= UINT64_MAX - sc &&
					    (uint64_t)sc <= (UINT64_MAX - tr->stts_delta) / sd) {
						tr->stts_samples += sc;
						tr->stts_delta += (uint64_t)sc * (uint64_t)sd;
					}
				}
			}
		}
		pos = next;
	}
}

static void
mp4_parse_mdia(FILE *f, uint64_t start, uint64_t end, struct mkv_state *ms)
{
	struct mp4_track tr;
	uint64_t pos = start;
	int boxes = 0;

	memset(&tr, 0, sizeof(tr));
	while (pos < end && boxes++ < 64) {
		char btype[4];
		uint64_t pay, next;

		if (!mp4_read_box(f, pos, end, btype, &pay, &next))
			break;
		if (!memcmp(btype, "mdhd", 4)) {
			unsigned char mbuf[32];
			uint64_t plen = next - pay;
			size_t want = (plen < sizeof(mbuf)) ? (size_t)plen : sizeof(mbuf);
			if (want >= 20 && fread(mbuf, 1, want, f) == want) {
				if (mbuf[0] == 0)
					tr.timescale = rd_be32(mbuf + 12);
				else if (mbuf[0] == 1 && want >= 24)
					tr.timescale = rd_be32(mbuf + 20);
			}
		} else if (!memcmp(btype, "hdlr", 4)) {
			unsigned char hbuf[12];
			if (next - pay >= 12 && fread(hbuf, 1, 12, f) == 12) {
				if (!memcmp(hbuf + 8, "vide", 4))
					tr.is_video = 1;
				else if (!memcmp(hbuf + 8, "soun", 4))
					tr.is_audio = 1;
			}
		} else if (!memcmp(btype, "minf", 4)) {
			uint64_t mpos = pay;
			int mboxes = 0;
			while (mpos < next && mboxes++ < 64) {
				char mtype[4];
				uint64_t mpay, mnext;
				if (!mp4_read_box(f, mpos, next, mtype, &mpay, &mnext))
					break;
				if (!memcmp(mtype, "stbl", 4)) {
					mp4_parse_stbl(f, mpay, mnext, &tr);
					break;
				}
				mpos = mnext;
			}
		}
		pos = next;
	}

	if (tr.is_video && !ms->have_video && tr.have_stsd && tr.width > 0 && tr.height > 0) {
		ms->have_video = 1;
		ms->width = tr.width;
		ms->height = tr.height;
		if (tr.timescale > 0 && tr.stts_samples > 0 && tr.stts_delta > 0)
			ms->fps = ((double)tr.timescale * (double)tr.stts_samples) / (double)tr.stts_delta;
		mp4_map_video_codec(tr.codec4, &ms->vids_long, ms->vids_short);
	} else if (tr.is_audio && !ms->have_audio && tr.have_stsd) {
		ms->have_audio = 1;
		ms->hz = tr.hz;
		ms->ch = tr.ch;
		mp4_map_audio_codec(tr.codec4, &ms->auds_long, ms->auds_short);
	}
}

static int
parse_mp4(FILE *f, off_t fsize, struct VIDEO *vinfo)
{
	uint64_t file_size = (fsize > 0) ? (uint64_t)fsize : 0ULL;
	uint64_t pos = 0;
	struct mkv_state ms;
	int top_boxes = 0;

	if (file_size < 16)
		return 1;

	memset(&ms, 0, sizeof(ms));
	ms.vids_long = "Unknown codec";
	ms.auds_long = "Unknown codec";

	while (pos < file_size && top_boxes++ < 128) {
		char btype[4];
		uint64_t pay, next;

		if (!mp4_read_box(f, pos, file_size, btype, &pay, &next))
			break;
		if (!memcmp(btype, "moov", 4)) {
			uint64_t mpos = pay;
			int mboxes = 0;
			while (mpos < next && mboxes++ < 128 && !(ms.have_video && ms.have_audio)) {
				char mtype[4];
				uint64_t mpay, mnext;
				if (!mp4_read_box(f, mpos, next, mtype, &mpay, &mnext))
					break;
				if (!memcmp(mtype, "trak", 4)) {
					uint64_t tpos = mpay;
					int tboxes = 0;
					while (tpos < mnext && tboxes++ < 64) {
						char ttype[4];
						uint64_t tpay, tnext;
						if (!mp4_read_box(f, tpos, mnext, ttype, &tpay, &tnext))
							break;
						if (!memcmp(ttype, "mdia", 4)) {
							mp4_parse_mdia(f, tpay, tnext, &ms);
							break;
						}
						tpos = tnext;
					}
				}
				mpos = mnext;
			}
			break;
		}
		pos = next;
	}

	if (!ms.have_video)
		return 2;

	commit_video_info(vinfo, ms.width, ms.height, ms.fps, ms.hz, ms.ch,
	                  ms.vids_long, ms.vids_short, ms.auds_long, ms.auds_short);
	return 0;
}

int avinfo(char *filename, struct VIDEO *vinfo)
{
	FILE *f;
	struct stat st;
	unsigned char magic[12];
	FOURCC tag, list = 0, vids = 0, type = 0;
	DWORD size, hz = 0;
	WORD auds = 0, ch = 0;
	double fps = 0.0;
	int width = 0, height = 0, i, ret = 0;
	char fourcc_vids[5], auds_hex[16];
	const char *_vids = "Unknown codec", *_auds = "Unknown codec";

	f = fopen(filename, "rb");

	if (!f) {
		d_log("avinfo: Unable to open file.\n");
		return 1;
	}
	if (fstat(fileno(f), &st) != 0) {
		ret = 1;
		goto out;
	}
	if (fread(magic, 1, sizeof(magic), f) != sizeof(magic)) {
		d_log("avinfo: Premature end of file.\n");
		ret = 1;
		goto out;
	}

	if (magic[0] == 0x1A && magic[1] == 0x45 && magic[2] == 0xDF && magic[3] == 0xA3) {
		ret = parse_mkv(f, st.st_size, vinfo);
		goto out;
	}
	if (is_mp4_header(magic)) {
		ret = parse_mp4(f, st.st_size, vinfo);
		goto out;
	}

	memcpy(&tag, magic, sizeof(tag));
	memcpy(&size, magic + 4, sizeof(size));
	if (!tag || !size) {
		ret = 1;
		goto out;
	}
	if (tag != MKTAG('R','I','F','F')) {
		d_log("avinfo: Not a RIFF/MKV/MP4 file.\n");
		ret = 2;
		goto out;
	}
	memcpy(&tag, magic + 8, sizeof(tag));
	if (!tag) {
		ret = 1;
		goto out;
	}
	if (tag != MKTAG('A','V','I',' ')) {
		d_log("avinfo: Not an AVI file.\n");
		ret = 2;
		goto out;
	}
	while (1) {
		off_t chunk_start, padded;

		if (fread(&tag, sizeof(tag), 1, f) != 1 ||
		    fread(&size, sizeof(size), 1, f) != 1) {
			d_log("avinfo: Premature end of file.\n");
			ret = 1;
			goto out;
		}
		if (!tag) {
			d_log("avinfo: Invalid file format.\n");
			ret = 2;
			goto out;
		}
		if (tag == MKTAG('L','I','S','T')) {
			if (size < 4) {
				d_log("avinfo: Truncated LIST chunk.\n");
				ret = 2;
				goto out;
			}
			if (fread(&list, sizeof(list), 1, f) != 1) {
				d_log("avinfo: Premature end of file.\n");
				ret = 1;
				goto out;
			}
			if (list == MKTAG('m','o','v','i'))
				break;
			continue;
		}

		chunk_start = ftello(f);
		padded = (off_t)size + (off_t)(size & 1U);
		if (chunk_start < 0 || padded < 0 ||
		    (st.st_size >= 0 && chunk_start > st.st_size - padded)) {
			d_log("avinfo: Chunk size exceeds file size.\n");
			ret = 1;
			goto out;
		}

		if (tag == MKTAG('a','v','i','h')) {
			AVIMAINHEADER avih;

			memset(&avih, 0, sizeof(avih));
			if (size >= sizeof(avih) && fread(&avih, sizeof(avih), 1, f) == 1) {
				width = avih.dwWidth;
				height = avih.dwHeight;
			} else {
				d_log("avinfo: short read on avih, skipping\n");
			}
		} else if (tag == MKTAG('s','t','r','h')) {
			AVISTREAMHEADER strh;

			memset(&strh, 0, sizeof(strh));
			if (size >= sizeof(strh) && fread(&strh, sizeof(strh), 1, f) == 1) {
				if ((type = strh.fccType) == MKTAG('v','i','d','s')) {
					vids = strh.fccHandler;
					fps = (strh.dwScale != 0) ?
					      ((double)strh.dwRate / (double)strh.dwScale) : 0.0;
				}
			} else {
				d_log("avinfo: short read on strh, skipping\n");
			}
		} else if (tag == MKTAG('s','t','r','f')) {
			if (type == MKTAG('a','u','d','s')) {
				WAVEFORMATEX wave;

				memset(&wave, 0, sizeof(wave));
				if (size >= sizeof(wave) && fread(&wave, sizeof(wave), 1, f) == 1) {
					hz = wave.nSamplesPerSec;
					ch = wave.nChannels;
					auds = wave.wFormatTag;
				} else {
					d_log("avinfo: short read on wave, skipping\n");
				}
			}

			if (type == MKTAG('v','i','d','s') && !vids) {
				BITMAPINFOHEADER bm;

				memset(&bm, 0, sizeof(bm));
				if (size >= sizeof(bm) && fread(&bm, sizeof(bm), 1, f) == 1) {
					vids = bm.biCompression;
				} else {
					d_log("avinfo: short read on bm, skipping\n");
				}
			}
		}

		if (fseeko(f, chunk_start + padded, SEEK_SET) != 0) {
			ret = 1;
			goto out;
		}
	}

	for (i = 0; audio_formats[i].tag; i++)
		if (audio_formats[i].tag == auds)
			_auds = audio_formats[i].descr;

	strcpy(fourcc_vids, (char *)fourcc(vids));

	for (i = 0; video_formats[i].tag; i++)
		if (!strcasecmp(video_formats[i].tag, fourcc_vids))
			_vids = video_formats[i].descr;

	snprintf(auds_hex, sizeof(auds_hex), "0x%.4x", (unsigned int)auds);
	commit_video_info(vinfo, width, height, fps, (unsigned long)hz, (int)ch,
	                  _vids, (const char *)fourcc(vids), _auds,
	                  (hz || ch || auds) ? auds_hex : "");
	if (!(hz || ch || auds))
		snprintf(vinfo->audiotype, sizeof(vinfo->audiotype), "0x%.4x", (unsigned int)auds);

out:
	fclose(f);
	return ret;
}


/*
 * First Version: 2015.07.26	Sked
 * Description: get the start of the audio header by checking if an ID3v2 header
 *		is present and getting the size of the tag and if an optional
 *		footer is present.
 *		This function changes the offset of the open file to it's start.
 *		Returns -1 if an error occurs.
 */
int get_audio_header_start(int fd) {
	int result = -1;
	unsigned char id3v2_header[10];
	ssize_t n;

	/* Go to start of file, read first 10 bytes and check if an ID3v2 header */
	if (lseek(fd, 0, SEEK_SET) >= 0 && (n = read(fd, id3v2_header, sizeof(id3v2_header))) >= 0) {
		if (n == (ssize_t)sizeof(id3v2_header) &&
		    memcmp(id3v2_header, "ID3", 3) == 0 &&
		    !(id3v2_header[6] & 0x80) && !(id3v2_header[7] & 0x80) &&
		    !(id3v2_header[8] & 0x80) && !(id3v2_header[9] & 0x80)) {
			/* ID3V2 uses synchsafe integers hence this bitmanipulation.
			 * Reference: http://www.id3.org/id3v2.4.0-structure.txt
			 */
			unsigned int tag_size =
				((unsigned int)id3v2_header[6] << 21) |
				((unsigned int)id3v2_header[7] << 14) |
				((unsigned int)id3v2_header[8] << 7) |
				(unsigned int)id3v2_header[9];
			tag_size += 10U;
			/* check for footer which adds 10 bytes */
			if (id3v2_header[5] & 16) {
				tag_size += 10U;
			}
			result = (int)tag_size;
		} else {
			result = 0;
		}
	}

	/* return to start of file */
	lseek(fd, 0, SEEK_SET);

	return result;
}
