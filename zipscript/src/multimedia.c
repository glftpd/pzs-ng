#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <ctype.h>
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

int avinfo(char *filename, struct VIDEO *vinfo)
{
	FILE *f;
	struct stat st;
	FOURCC tag, list = 0, vids = 0, type = 0;
	DWORD size, hz = 0;
	WORD auds = 0, ch = 0;
	double fps = 0.0, aspect = 0.0;
	int width = 0, height = 0, i, ret = 0;
	char buf[1024], fourcc_vids[5];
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
	if (!(tag = get32(f))) {
		ret = 1;
		goto out;
	}
	if (!(size = get32(f))) {
		ret = 1;
		goto out;
	}

	if (tag != MKTAG('R','I','F','F')) {
		d_log("avinfo: Not a RIFF file.\n");
		ret = 2;
		goto out;
	}
	if (!(tag = get32(f))) {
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

	aspect = (height > 0) ? ((double)width / (double)height) : 0.0;
	if (hz || ch || auds)
		snprintf(buf, sizeof(buf),
			"Video: %dx%d (%.2f), %.3f fps, %s [%s] - "
			"Audio: %uHz, %uch, %s [0x%.4x]",
			width, height, aspect, fps, _vids, fourcc(vids),
			(unsigned int)hz, (unsigned int)ch, _auds, (unsigned int)auds);
	else
		snprintf(buf, sizeof(buf),
			"Video: %dx%d (%.2f), %.3f fps, %s [%s] - "
			"No audio",
			width, height, aspect, fps, _vids, fourcc(vids));
	d_log("avinfo: %s\n", buf);
	vinfo->width = width;
	vinfo->height = height;
	vinfo->fps = fps;
	vinfo->hz = hz;
	vinfo->ch = ch;
	snprintf(vinfo->vids, sizeof(vinfo->vids), "%s", _vids);
	snprintf(vinfo->fourcc, sizeof(vinfo->fourcc), "%s", fourcc(vids));
	snprintf(vinfo->audio, sizeof(vinfo->audio), "%s", _auds);
	snprintf(vinfo->audiotype, sizeof(vinfo->audiotype), "0x%.4x", auds);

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
