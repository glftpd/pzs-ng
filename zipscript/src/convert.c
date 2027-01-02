#include <stdlib.h>
#include <stdio.h>
#include <sys/types.h>
#include <ctype.h>
#include <time.h>
#include <math.h>
#include "objects.h"
#include "zsfunctions.h"
#include "../conf/zsconfig.h"
#include "zsconfig.defaults.h"

#include "convert.h"

char output[2048], output2[1024];

char *
hms(char *ttime, double secs)
{
	int tmp = 0;
	int total_secs = (int)secs;
	double fractional = secs - total_secs;
	int hours = 0, mins = 0, remaining_secs;

	remaining_secs = total_secs;
	hours = remaining_secs / 3600;
	remaining_secs %= 3600;
	mins = remaining_secs / 60;
	remaining_secs %= 60;

	if (hours)
		tmp += sprintf(ttime + tmp, "%ih", hours);
	if (mins)
		tmp += sprintf(ttime + tmp, "%im", mins);
	if (remaining_secs || (!hours && !mins)) {
		tmp += sprintf(ttime + tmp, "%i", remaining_secs);
		if (time_precision > 0 && fractional > 0 && (time_decimals_over_minute || (!hours && !mins))) {
			tmp += sprintf(ttime + tmp, ".%0*d", time_precision, (int)(fractional * pow(10, time_precision)));
		}
		tmp += sprintf(ttime + tmp, "s");
	}

	return ttime;
}

static void
format_human_size(char *buf, size_t bufsz, unsigned long long bytes, int prec)
{
	double		hsize = (double)bytes;
	const char	*hunit = "B";
	int		hprec = (prec >= 0 ? (prec > 12 ? 12 : prec) : 2);

	if (hsize >= 1024.0 * 1024.0 * 1024.0 * 1024.0) {
		hsize /= 1024.0 * 1024.0 * 1024.0 * 1024.0;
		hunit = "TB";
	} else if (hsize >= 1024.0 * 1024.0 * 1024.0) {
		hsize /= 1024.0 * 1024.0 * 1024.0;
		hunit = "GB";
	} else if (hsize >= 1024.0 * 1024.0) {
		hsize /= 1024.0 * 1024.0;
		hunit = "MB";
	} else if (hsize >= 1024.0) {
		hsize /= 1024.0;
		hunit = "KB";
	}
	snprintf(buf, bufsz, "%.*f %s", hprec, hsize, hunit);
}

/* average speed per file: "speed" is the sum, in bytes/s, over "files" files */
static void
format_human_speed(char *buf, size_t bufsz, double speed, double files, int prec)
{
	size_t		len;

	format_human_size(buf, bufsz, files > 0 && speed > 0 ? (unsigned long long)(speed / files) : 0ULL, prec);
	len = strlen(buf);
	snprintf(buf + len, bufsz - len, "/s");
}



/*
 * Modified: 01.16.2002
 */
char           *
convert_user(struct VARS *raceI, struct USERINFO *userI, struct GROUPINFO **groupI, char *instr, short int userpos)
{
	int		val1;
	int		val2;
	char           *out_p;
	char		*out_end;
	char           *m;
	char		ctrl      [255];

	out_p = output2;
	out_end = output2 + sizeof(output2) - 1;
	bzero(out_p, (int)sizeof(out_p));
	bzero(ctrl, (int)sizeof(ctrl));

	if (instr) {
		for (; *instr; instr++) {
			if (*instr == '%') {
				instr++;
				m = instr;
				if (*instr == '-' && isdigit(*(instr + 1)))
					instr += 2;
				while (isdigit(*instr))
					instr++;
				if (m != instr && instr-m < (int)sizeof(ctrl)) {
					snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
					val1 = strtol(ctrl, NULL, 10);
				} else
					val1 = 0;
				if (*instr == '.') {
					instr++;
					m = instr;
					if (*instr == '-' && isdigit(*(instr + 1)))
						instr += 2;
					while (isdigit(*instr))
						instr++;
					if (m != instr && instr-m < (int)sizeof(ctrl)) {
						snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
						val2 = strtol(ctrl, NULL, 10);
					} else
						val2 = 0;
				} else {
					val2 = -1;
				}

				if (!*instr)	/* trailing % - stop at the terminator */
					break;
				switch (*instr) {
/*				case 'B':
 *					out_p += bappend(out_p, out_end, "\\002");
 *					break;
 */				case 'K':
					out_p += bappend(out_p, out_end, "%s", raceI->user.tagline);
					break;
				case 'F':
					out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(raceI->misc.fastest_user[0] / 1024.));
					break;
				case 'n':
					out_p += bappend(out_p, out_end, "%*i", val1, (int)userpos + 1);
					break;
				case 'N':
					if ((int)userpos == 0) {
						out_p += bappend(out_p, out_end, winner);
					} else {
						out_p += bappend(out_p, out_end, loser);
					}
					break;
				case 'u':
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)userI->name);
					break;
				case 'g':
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)groupI[userI->group]->name);
					break;
				case 'U':
					sprintf(ctrl, "%s/%s", userI->name, groupI[userI->group]->name);
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)ctrl);
					break;
				case 'b':
					out_p += bappend(out_p, out_end, "%*f", val1, (double)userI->bytes);
					break;
				case 'k':
					out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(userI->bytes / 1024.));
					break;
				case 'm':
					out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)((userI->bytes >> 10) / 1024.));
					break;
				case '!':
				{
					char hbuf[64];
					format_human_size(hbuf, sizeof(hbuf),
					    userI->bytes > 0 ? (unsigned long long)userI->bytes : 0ULL, val2);
					out_p += bappend(out_p, out_end, "%*s", val1, hbuf);
				}
					break;
				case 'p':
					out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(userI->bytes * 100. / raceI->total.size));
					break;
				case 'f':
					out_p += bappend(out_p, out_end, "%*i", val1, (int)userI->files);
					break;
				case 'S':
					out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(raceI->misc.slowest_user[0] / 1024.));
					break;
				case 's':
					out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(userI->speed / 1024. / userI->files));
					break;
				case '+':
				{
					char hbuf[64];
					format_human_speed(hbuf, sizeof(hbuf), (double)userI->speed, (double)userI->files, val2);
					out_p += bappend(out_p, out_end, "%*s", val1, hbuf);
				}
					break;

				case 'D':
					out_p += bappend(out_p, out_end, "%*llu", val1, (unsigned long long)userI->dayup);
					break;
				case 'W':
					out_p += bappend(out_p, out_end, "%*llu", val1, (unsigned long long)userI->wkup);
					break;
				case 'M':
					out_p += bappend(out_p, out_end, "%*llu", val1, (unsigned long long)userI->monthup);
					break;
				case 'A':
					out_p += bappend(out_p, out_end, "%*llu", val1, (unsigned long long)userI->allup);
					break;
				case '%':
					BAPPEND_PUTC(out_p, out_end, *instr);
					break;
				case '~':
					out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.current_path);
					break;
				case '^':
					out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.basepath);
					break;
				}
			} else {
				BAPPEND_PUTC(out_p, out_end, *instr);
			}
		}
	}
	*out_p = 0;
	return output2;
}




/*
 * Modified: 01.16.2002
 */
char           *
convert_group(struct VARS *raceI, struct GROUPINFO *groupI, char *instr, short int grouppos)
{
	int		val1;
	int		val2;
	char           *out_p;
	char		*out_end;
	char           *m;
	char		ctrl      [15];

	out_p = output2;
	out_end = output2 + sizeof(output2) - 1;

	bzero(out_p, (int)sizeof(out_p));
	bzero(ctrl, (int)sizeof(ctrl));

	for (; *instr; instr++)
		if (*instr == '%') {
			instr++;
			m = instr;
			if (*instr == '-' && isdigit(*(instr + 1)))
				instr += 2;
			while (isdigit(*instr))
				instr++;
			if (m != instr && instr-m < (int)sizeof(ctrl)) {
				snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
				val1 = strtol(ctrl, NULL, 10);
			} else {
				val1 = 0;
			}

			if (*instr == '.') {
				instr++;
				m = instr;
				if (*instr == '-' && isdigit(*(instr + 1)))
					instr += 2;
				while (isdigit(*instr))
					instr++;
				if (m != instr && instr-m < (int)sizeof(ctrl)) {
					snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
					val2 = strtol(ctrl, NULL, 10);
				} else {
					val2 = 0;
				}
			} else {
				val2 = -1;
			}

			if (!*instr)	/* trailing % - stop at the terminator */
				break;
			switch (*instr) {
/*			case 'B':
 *				out_p += bappend(out_p, out_end, "\\002");
 *				break;
 */			case 'K':
				out_p += bappend(out_p, out_end, "%s", raceI->user.tagline);
				break;
			case 'n':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)grouppos + 1);
				break;
			case 'N':
				if ((int)grouppos == 0) {
					out_p += bappend(out_p, out_end, winner);
				} else {
					out_p += bappend(out_p, out_end, loser);
				}
				break;
			case 'g':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)groupI->name);
				break;
			case 'b':
				out_p += bappend(out_p, out_end, "%*lld", val1, (long long)groupI->bytes);
				break;
			case 'k':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(groupI->bytes / 1024.));
				break;
			case 'm':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)((groupI->bytes >> 10) / 1024.));
				break;
			case '!':
			{
				char hbuf[64];
				format_human_size(hbuf, sizeof(hbuf),
				    groupI->bytes > 0 ? (unsigned long long)groupI->bytes : 0ULL, val2);
				out_p += bappend(out_p, out_end, "%*s", val1, hbuf);
			}
				break;
			case 'p':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(groupI->bytes * 100.0 / raceI->total.size));
				break;
			case 'f':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)groupI->files);
				break;
			case 's':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(groupI->speed / 1024. / groupI->files));
				break;
			case '+':
			{
				char hbuf[64];
				format_human_speed(hbuf, sizeof(hbuf), (double)groupI->speed, (double)groupI->files, val2);
				out_p += bappend(out_p, out_end, "%*s", val1, hbuf);
			}
				break;
			case 'u':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)groupI->users);
				break;
			case '%':
				BAPPEND_PUTC(out_p, out_end, *instr);
				break;
			case '~':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.current_path);
				break;
			case '^':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.basepath);
				break;
			}
		} else
			BAPPEND_PUTC(out_p, out_end, *instr);
	*out_p = 0;
	return output2;
}

char           *
convert_audio(struct VARS *raceI, char *instr)
{
	int		val1      , val2;
	char           *out_p;
	char		*out_end;
	char           *m;
	char		ctrl      [15];

	out_p = output2;
	out_end = output2 + sizeof(output2) - 1;

	bzero(out_p, (int)sizeof(out_p));
	bzero(ctrl, (int)sizeof(ctrl));

	for (; *instr; instr++)
		if (*instr == '%') {
			instr++;
			m = instr;
			if (*instr == '-' && isdigit(*(instr + 1)))
				instr += 2;
			while (isdigit(*instr))
				instr++;
			if (m != instr && instr-m < (int)sizeof(ctrl)) {
				snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
				val1 = strtol(ctrl, NULL, 10);
			} else {
				val1 = 0;
			}
			if (*instr == '.') {
				instr++;
				m = instr;
				if (*instr == '-' && isdigit(*(instr + 1)))
					instr += 2;
				while (isdigit(*instr))
					instr++;
				if (m != instr && instr-m < (int)sizeof(ctrl)) {
					snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
					val2 = strtol(ctrl, NULL, 10);
				} else {
					val2 = 0;
				}
			} else {
				val2 = -1;
			}

			if (!*instr)	/* trailing % - stop at the terminator */
				break;
			switch (*instr) {
			case 'w':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (raceI->audio.id3_genre == NULL)?"Unknown":(char *)raceI->audio.id3_genre);
				break;
			case 'W':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.id3_album);
				break;
			case 'x':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.id3_artist);
				break;
			case 'y':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.id3_title);
				break;
			case 'Y':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.id3_year);
				break;
			case 'X':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.bitrate);
				break;
			case 'z':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.samplingrate);
				break;
			case 'h':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (raceI->audio.codec == NULL)?"Unknown":(char *)raceI->audio.codec);
				break;
			case '@':
				if (raceI->audio.vbr_oldnew == 1)
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, vbrnew);
				else
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, vbrold);
				break;
			case '_':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->audio.vbr_quality);
				break;
			case '/':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->audio.vbr_minimum_bitrate);
				break;
			case '\\':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->audio.vbr_noiseshaping);
				break;
			case '(':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_stereo_mode);
				break;
			case ')':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_unwise);
				break;
			case '|':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_source);
				break;
			case 'q':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (raceI->audio.layer == NULL)?"Unknown":(char *)raceI->audio.layer);
				break;
			case 'Q':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (raceI->audio.channelmode == NULL)?"Unknown":(char *)raceI->audio.channelmode);
				break;
			case 'i':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_version_string);
				break;
			case 'I':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_preset);
				break;
			case '~':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.current_path);
				break;
			case '^':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.basepath);
				break;
			}
		} else
			BAPPEND_PUTC(out_p, out_end, *instr);
	*out_p = 0;
	return output2;
}

char           *
convert_sitename(char *instr)
{
	int		val1;
	char  *out_p;
	char		*out_end;
	char      *m;
	char ctrl[15];

	out_p = output2;
	out_end = output2 + sizeof(output2) - 1;

	bzero(out_p, (int)sizeof(out_p));
	bzero(ctrl, (int)sizeof(ctrl));

	for (; *instr; instr++)
		if (*instr == '%') {
			instr++;
			m = instr;
			if (*instr == '-' && isdigit(*(instr + 1)))
				instr += 2;
			while (isdigit(*instr))
				instr++;
			if (m != instr && instr-m < (int)sizeof(ctrl)) {
				snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
				val1 = strtol(ctrl, NULL, 10);
			} else {
				val1 = 0;
			}
			if (*instr == '.') {
				instr++;
				m = instr;
				if (*instr == '-' && isdigit(*(instr + 1)))
					instr += 2;
				while (isdigit(*instr))
					instr++;
				if (m != instr && instr-m < (int)sizeof(ctrl)) {
					snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
				}
			}

			if (!*instr)	/* trailing % - stop at the terminator */
				break;
			switch (*instr) {
			case 'Z':
				out_p += bappend(out_p, out_end, "%*s", val1, short_sitename);
				break;
			case '%':
				BAPPEND_PUTC(out_p, out_end, *instr);
				break;
			}
		} else
			BAPPEND_PUTC(out_p, out_end, *instr);
	*out_p = 0;
	return output2;
}


/*
 * Modified: 01.23.2002
 */
char           *
convert(struct VARS *raceI, struct USERINFO **userI, struct GROUPINFO **groupI, char *instr)
{
	int		val1, val2, n;
	int		from, to, reverse;
	char		*out_p;
	char		*out_end;
	char		*m;
	char		ttime[40], ctrl[15];

	out_p = output;
	out_end = output + sizeof(output) - 1;

	bzero(out_p, (int)sizeof(out_p));
	bzero(ctrl, (int)sizeof(ctrl));

	for (; *instr; instr++)
		if (*instr == '%') {
			instr++;
			m = instr;
			if (*instr == '-' && isdigit(*(instr + 1)))
				instr += 2;
			while (isdigit(*instr))
				instr++;
			if (m != instr && instr-m < (int)sizeof(ctrl)) {
				snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
				val1 = strtol(ctrl, NULL, 10);
			} else {
				val1 = 0;
			}

			if (*instr == '.') {
				instr++;
				m = instr;
				if (*instr == '-' && isdigit(*(instr + 1)))
					instr += 2;
				while (isdigit(*instr))
					instr++;
				if (m != instr && instr-m < (int)sizeof(ctrl)) {
					snprintf(ctrl, sizeof(ctrl), "%.*s", (int)(instr - m), m);
					val2 = strtol(ctrl, NULL, 10);
				} else {
					val2 = 0;
				}
			} else {
				val2 = -1;
			}

			if (!*instr)	/* trailing % - stop at the terminator */
				break;
			switch (*instr) {
			case 'a':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(raceI->total.speed / 1024. / raceI->total.files));
				break;
			case '+':
			{
				char hbuf[64];
				format_human_speed(hbuf, sizeof(hbuf), (double)raceI->total.speed, (double)raceI->total.files, val2);
				out_p += bappend(out_p, out_end, "%*s", val1, hbuf);
			}
				break;
			case 'A':
			{
				double duration_sec = (raceI->total.stop_time.tv_sec - raceI->total.start_time.tv_sec) +
					(raceI->total.stop_time.tv_usec - raceI->total.start_time.tv_usec) / 1000000.0;
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)((raceI->total.size / duration_sec) / 1024.));
			}
				break;
			case 'b':
				out_p += bappend(out_p, out_end, "%*lld", val1, (long long)raceI->total.size);
				break;
/*			case 'B':
 *				out_p += bappend(out_p, out_end, "\\002");
 *				break;
 */			case 'K':
				out_p += bappend(out_p, out_end, "%s", raceI->user.tagline);
				break;
			case 'c':
				from = to = reverse = 0;
				instr++;
				m = instr;
				if (*instr == '-') {
					reverse = 1;
					instr++;
				}
				for (; isdigit(*instr); instr++) {
					from *= 10;
					from += *instr - 48;
				}

				if (*instr == '-') {
					instr++;
					for (; isdigit(*instr); instr++) {
						to *= 10;
						to += *instr - 48;
					}
					if (to == 0 || to >= raceI->total.groups) {
						to = raceI->total.groups - 1;
					}
				}
				if (to < from) {
					to = from;
				}
				if (reverse == 1) {
					n = from;
					from = raceI->total.groups - 1 - to;
					to = raceI->total.groups - 1 - n;
				}
				if (from < 0)	/* reverse range wider than the list */
					from = 0;
				if (from >= raceI->total.groups) {
					to = -1;
				}
				for (n = from; n <= to; n++) {
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, convert_group(raceI, groupI[groupI[n]->pos], group_info, n));
				}
				instr--;
				break;
			case 'C':
				from = to = reverse = 0;
				instr++;
				m = instr;
				if (*instr == '-') {
					reverse = 1;
					instr++;
				}
				for (; isdigit(*instr); instr++) {
					from *= 10;
					from += *instr - 48;
				}
				if (*instr == '-') {
					instr++;
					for (; isdigit(*instr); instr++) {
						to *= 10;
						to += *instr - 48;
					}
					if (to == 0 || to >= raceI->total.users) {
						to = raceI->total.users - 1;
					}
				}
				if (to < from) {
					to = from;
				}
				if (reverse == 1) {
					n = from;
					from = raceI->total.users - 1 - to;
					to = raceI->total.users - 1 - n;
				}
				if (from < 0)	/* reverse range wider than the list */
					from = 0;
				if (from >= raceI->total.users) {
					to = -1;
				}
				for (n = from; n <= to; n++) {
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, convert_user(raceI, userI[userI[n]->pos], groupI, user_info, n));
				}
				instr--;
				break;
			case 'd':
			{
				double duration_sec = (raceI->total.stop_time.tv_sec - raceI->total.start_time.tv_sec) +
					(raceI->total.stop_time.tv_usec - raceI->total.start_time.tv_usec) / 1000000.0;
#if ( time_format_seconds_only == TRUE )
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, duration_sec);
#else
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)hms(ttime, duration_sec));
#endif
			}
				break;
			case '$':
			{
				double duration_sec = (raceI->total.stop_time.tv_sec - raceI->total.start_time.tv_sec) +
					(raceI->total.stop_time.tv_usec - raceI->total.start_time.tv_usec) / 1000000.0;
				double eta_sec = ((((duration_sec + (raceI->total.files - raceI->total.files_missing) > 0 ? duration_sec + (raceI->total.files - raceI->total.files_missing) : 1)) / (raceI->total.files - raceI->total.files_missing)) * raceI->total.files) - duration_sec;
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)hms(ttime, eta_sec));
			}
				break;
			case '&':
				out_p += bappend(out_p, out_end, "%llu", (unsigned long long)time(0));
				break;
			case 'e':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)((raceI->file.size * raceI->total.files >> 10) / 1024.));
				break;
			case 'f':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->total.files);
				break;
			case 'F':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->total.files - (int)raceI->total.files_missing);
				break;
			case 'g':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->total.groups);
				break;
			case 'G':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->user.group);
				break;
			case 'k':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)((raceI->total.size > 0 ? raceI->total.size : 1) / 1024.));
				break;
			case 'l':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)convert_user(raceI, userI[raceI->misc.slowest_user[1]], groupI, slowestfile, 0));
				break;
			case 'L':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)convert_user(raceI, userI[raceI->misc.fastest_user[1]], groupI, fastestfile, 0));
				break;
			case 'm':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)((raceI->total.size >> 10) / 1024.));
				break;
			case '!':
			{
				char hbuf[64];
				format_human_size(hbuf, sizeof(hbuf),
				    raceI->total.size > 0 ? (unsigned long long)raceI->total.size : 0ULL, val2);
				out_p += bappend(out_p, out_end, "%*s", val1, hbuf);
			}
				break;
			case 'N':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)((raceI->total.size >> 10) * 1024. / 1000. /1000.));
				break;
			case 'M':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->total.files_missing);
				break;
			case 'n':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->file.name);
				break;
			case 'o':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->total.files_bad);
				break;
			case 'O':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)((raceI->total.bad_size >> 10) / 1024.));
				break;
			case 'p':
			{
				double pct = 0.0;
				if (raceI->total.files > 0) {
					pct = (double)(raceI->total.files - raceI->total.files_missing) * 100.0 / raceI->total.files;
					/* never round up to 100% while files are still missing */
					if (raceI->total.files_missing > 0) {
						int prec = val2 < 0 ? 6 : (val2 > 12 ? 12 : val2);
						double scale = 1.0;
						int i;
						for (i = 0; i < prec; i++)
							scale *= 10.0;
						if (pct > 100.0 - 1.0 / scale)
							pct = 100.0 - 1.0 / scale;
					}
				}
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, pct);
			}
				break;
			case 'P':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(raceI->total.bad_size / 1024.));
				break;
			case 'S':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(raceI->file.speed / 1024.));
				break;	/* KB/s */
			case '#':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(raceI->file.speed / 1024. / 1024.));
				break;	/* MB/s */
			case 's':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, (double)(raceI->file.speed * 8 / 1000. / 1000.));
				break;	/* Mbps */
			case 'r':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->misc.release_name);
				break;
			case 'R':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->misc.racer_list);
				break;
			case 'B':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->misc.total_racer_list);
				break;
			case 't':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->misc.top_messages[1]);
				break;
			case 'T':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->misc.top_messages[0]);
				break;
			case 'u':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->total.users);
				break;
			case 'U':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->user.name);
				break;
			case 'v':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->misc.error_msg);
				break;
			case 'V':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->misc.progress_bar);
				break;

				/* Audio */

			case 'w':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (raceI->audio.id3_genre == NULL)?"Unknown":(char *)raceI->audio.id3_genre);
				break;
			case 'W':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.id3_album);
				break;
			case 'x':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.id3_artist);
				break;
			case 'y':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.id3_title);
				break;
			case 'Y':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.id3_year);
				break;
			case 'X':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.bitrate);
				break;
			case 'z':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.samplingrate);
				break;
			case 'h':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (raceI->audio.codec == NULL)?"Unknown":(char *)raceI->audio.codec);
				break;
			case 'q':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (raceI->audio.layer == NULL)?"Unknown":(char *)raceI->audio.layer);
				break;
			case 'Q':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (raceI->audio.channelmode == NULL)?"Unknown":(char *)raceI->audio.channelmode);
				break;
			case '@':
				if (raceI->audio.vbr_oldnew == 1)
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, vbrnew);
				else
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, vbrold);
				break;
			case '_':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->audio.vbr_quality);
				break;
			case '/':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->audio.vbr_minimum_bitrate);
				break;
			case '\\':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->audio.vbr_noiseshaping);
				break;
			case '(':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_stereo_mode);
				break;
			case ')':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_unwise);
				break;
			case '|':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_source);
				break;
			case 'j':
				if (raceI->audio.is_vbr == 1)
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, convert_audio(raceI, audio_vbr));
				else
					out_p += bappend(out_p, out_end, "%*.*s", val1, val2, convert_audio(raceI, audio_cbr));
				break;
			case 'i':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_version_string);
				break;
			case 'I':
				out_p += bappend(out_p, out_end, "%*.*s", val1, val2, (char *)raceI->audio.vbr_preset);
				break;

				/* Video */

			case 'D':
				out_p += bappend(out_p, out_end, "%*i", val1, raceI->avinfo.width);
				break;
			case 'E':
				out_p += bappend(out_p, out_end, "%*i", val1, raceI->avinfo.height);
				break;
			case 'H':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2, raceI->avinfo.fps);
				break;
			case ';':
				out_p += bappend(out_p, out_end, "%*.*f", val1, val2,
				    raceI->avinfo.height > 0 ? (double)raceI->avinfo.width / raceI->avinfo.height : 0.0);
				break;
			case ':':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->avinfo.vids);
				break;
			case ',':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->avinfo.fourcc);
				break;
			case '`':
				out_p += bappend(out_p, out_end, "%*lu", val1, raceI->avinfo.hz);
				break;
			case '=':
				out_p += bappend(out_p, out_end, "%*i", val1, (int)raceI->avinfo.ch);
				break;
			case '>':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->avinfo.audio);
				break;
			case '<':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->avinfo.audiotype);
				break;

				/* Other */

			case 'J':
				BAPPEND_PUTC(out_p, out_end, raceI->file.compression_method);
				break;
			case 'Z':
				out_p += bappend(out_p, out_end, "%*s", val1, short_sitename);
				break;
			case '%':
				BAPPEND_PUTC(out_p, out_end, *instr);
				break;
			case '?':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.current_path);
				break;
			case '~':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.current_path);
				break;
			case '^':
				out_p += bappend(out_p, out_end, "%*s", val1, raceI->misc.basepath);
				break;
			}
		} else
			BAPPEND_PUTC(out_p, out_end, *instr);
	*out_p = 0;
	return output;
}

/* Converts cookies in incomplete indicators */
char		normal_buf	[FILE_MAX];
char		nfo_buf		[FILE_MAX];
char		sample_buf	[FILE_MAX];
char		sfv_buf		[FILE_MAX];
char           *
incomplete(char *instr, char path[2][PATH_MAX], struct VARS *raceI, int l_type)
{
	char	*buf_p, *buf_end;
	char	sectiondir[PATH_MAX];
	int	c, len, n;

	if (l_type == INCOMPLETE_NORMAL)
		buf_p = normal_buf;
	else if (l_type == INCOMPLETE_NFO)
		buf_p = nfo_buf;
	else if (l_type == INCOMPLETE_SAMPLE)
		buf_p = sample_buf;
	else if (l_type == INCOMPLETE_SFV)
		buf_p = sfv_buf;
	else
		return NULL;

	bzero(buf_p, FILE_MAX);
	buf_end = buf_p + FILE_MAX - 1;	/* leave room for the terminator */

	/* every field is bounded against buf_end and truncates instead of
	 * overflowing - the last two path components (%0/%1) are uploader-
	 * chosen directory names up to NAME_MAX bytes (same class as 0002) */
	for (; *instr && buf_p < buf_end; instr++)
		if (*instr == '%') {
			instr++;
			if (!*instr)	/* trailing % - stop at the terminator */
				break;
			switch (*instr) {
			case '3':
				n = 0;
				c = strlen(sitepath_dir);
				len = strlen(raceI->misc.basepath);
				if (len > c && raceI->misc.basepath[c] == '/') ++c;
				while (len > c && raceI->misc.basepath[c] != '/' && n < (int)sizeof(sectiondir) - 1) {
					sectiondir[n] = raceI->misc.basepath[c];
					++c;
					++n;
				}
				sectiondir[n] = '\0';
				buf_p += bappend(buf_p, buf_end, "%s", sectiondir);
				break;
			case '2':
				buf_p += bappend(buf_p, buf_end, "%s", raceI->sectionname);
				break;
			case '1':
				buf_p += bappend(buf_p, buf_end, "%s", path[0]);
				break;
			case '0':
				buf_p += bappend(buf_p, buf_end, "%s", path[1]);
				break;
			case '%':
				BAPPEND_PUTC(buf_p, buf_end, '%');
				break;
			}
		} else {
			BAPPEND_PUTC(buf_p, buf_end, *instr);
		}
	*buf_p = 0;
	if (l_type == INCOMPLETE_NORMAL)
		return normal_buf;
	else if (l_type == INCOMPLETE_NFO)
		return nfo_buf;
	else if (l_type == INCOMPLETE_SAMPLE)
		return sample_buf;
	else if (l_type == INCOMPLETE_SFV)
		return sfv_buf;
	else
		return NULL;
}
