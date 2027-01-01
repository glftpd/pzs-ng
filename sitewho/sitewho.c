#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <ctype.h>
#include <math.h>

#include "structonline.h"
#include "sitewho.h"

int		debug = 0;
int		groups = 0, GROUPS = 0;

static struct ONLINE *user;
static struct GROUP **group;

long long	shmid;
struct shmid_ds	ipcbuf;
struct stat	filestat;

char           *header = 0, *footer = 0, *glpath = 0, *mpaths = 0, *husers = 0, *hgroups = 0, *ipckey = 0, *glgroup = 0, *nocase = 0,
               *def_ipckey = "0x0000DEAD", *def_glgroup = "/etc/group", *def_nocase = "false", 
	       *def_husers = "pzs-ng", *def_hgroups = "pzs-ng", *def_mpaths = "/ftp-data/pzs-ng", *def_glpath = "/glftpd/",
	       *def_count_hidden = "true", *count_hidden = 0, *def_header = "/ftp-data/misc/who.head",
	       *def_footer = "/ftp-data/misc/who.foot";
int		maxusers = 20 , showall = 0, uploads = 0, downloads = 0, onlineusers = 0, browsers = 0, idlers = 0, chidden = 1,
		idle_barrier = -1, def_idle_barrier = 30, threshold = -1, def_threshold = 1024;
double		total_dn_speed = 0, total_up_speed = 0;
int		totusers = 0;

#if ( GLVERSION == 13232 )
	static int	glversion = 13232;
#elif ( GLVERSION == 20032 )
	static int	glversion = 20032;
#elif ( GLVERSION == 20132 )
	static int	glversion = 20132;
#elif ( GLVERSION == 20232 )
	static int	glversion = 20232;
#elif ( GLVERSION == 20164 )
	static int	glversion = 20164;
#else
	static int	glversion = 20264;
#endif

static double
json_finite(double v)
{
	return isfinite(v) ? v : 0.0;
}

static void
json_print_str(const char *s)
{
	const unsigned char *p = (const unsigned char *)(s ? s : "");

	putchar('"');
	while (*p) {
		unsigned char c = *p;
		switch (c) {
		case '"':  fputs("\\\"", stdout); p++; break;
		case '\\': fputs("\\\\", stdout); p++; break;
		case '\b': fputs("\\b", stdout);  p++; break;
		case '\f': fputs("\\f", stdout);  p++; break;
		case '\n': fputs("\\n", stdout);  p++; break;
		case '\r': fputs("\\r", stdout);  p++; break;
		case '\t': fputs("\\t", stdout);  p++; break;
		default:
			if (c < 0x20 || c == 0x7f) {
				printf("\\u%04x", (unsigned int)c);
				p++;
			} else if (c < 0x80) {
				putchar((int)c);
				p++;
			} else if ((c & 0xe0) == 0xc0 && c >= 0xc2 &&
				   (p[1] & 0xc0) == 0x80) {
				putchar((int)p[0]);
				putchar((int)p[1]);
				p += 2;
			} else if ((c & 0xf0) == 0xe0 &&
				   (p[1] & 0xc0) == 0x80 && (p[2] & 0xc0) == 0x80 &&
				   !(c == 0xe0 && p[1] < 0xa0) &&
				   !(c == 0xed && p[1] >= 0xa0)) {
				putchar((int)p[0]);
				putchar((int)p[1]);
				putchar((int)p[2]);
				p += 3;
			} else if ((c & 0xf8) == 0xf0 && c <= 0xf4 &&
				   (p[1] & 0xc0) == 0x80 && (p[2] & 0xc0) == 0x80 &&
				   (p[3] & 0xc0) == 0x80 &&
				   !(c == 0xf0 && p[1] < 0x90) &&
				   !(c == 0xf4 && p[1] >= 0x90)) {
				putchar((int)p[0]);
				putchar((int)p[1]);
				putchar((int)p[2]);
				putchar((int)p[3]);
				p += 4;
			} else {
				/* Non-UTF-8 byte: preserve losslessly as \u00xx */
				printf("\\u%04x", (unsigned int)c);
				p++;
			}
			break;
		}
	}
	putchar('"');
}

/* CORE CODE */
int 
main(int argc, char **argv)
{

#ifndef _WITH_SS5
	char		raw_output = 0;
	int		user_idx = 1;
#else
	char		raw_output = 2;
	int		user_idx = 2;
#endif
	int		gnum = 0;
	readconfig(argv[0]);
	if (!ipckey)
		ipckey = def_ipckey;
	if (!glgroup)
		glgroup = def_glgroup;
	if (!nocase)
		nocase = def_nocase;
	if (!husers)
		husers = def_husers;
	if (!hgroups)
		hgroups = def_hgroups;
	if (!mpaths)
		mpaths = def_mpaths;
	if (!glpath)
		glpath = def_glpath;
	if (!count_hidden)
		count_hidden = def_count_hidden;
	if (!header)
		header = def_header;
	if (!footer)
		footer = def_footer;
	if (idle_barrier < 0)
		idle_barrier = def_idle_barrier;
	if (threshold < 1)
		threshold = def_threshold;

	gnum = buffer_groups(glgroup, 0);

	if (argc > 1) {
		if (!strcasecmp(argv[1], "--raw")) {
			user_idx = 2;
			raw_output = 1;
		} else if (!strcasecmp(argv[1], "--ss5")) {
			user_idx = 2;
			raw_output = 2;
		} else if (!strcasecmp(argv[1], "--nbw")) {
			user_idx = 2;
			raw_output = 3;
		} else if (!strcasecmp(argv[1], "--json")) {
			user_idx = 2;
			raw_output = 4;
		}
	}
	if ((shmid = shmget((key_t) strtoll(ipckey, NULL, 16), 0, 0)) == -1) {
		char *target_user = (user_idx < argc) ? argv[user_idx] : NULL;
		if (raw_output == 4) {
			fputs("{\"users\":[],", stdout);
			showtotals(raw_output);
		} else if (!target_user || raw_output == 3) {
			if (!raw_output && strlen(header))
				show(header);
			showtotals(raw_output);
			if (!raw_output && strlen(footer))
				show(footer);
		} else {
			if (!raw_output)
				printf("\002%s\002 is not online\n", target_user);
			else
				printf("\"ERROR\" \"User %s not online.\"\n", target_user);
		}
		goto cleanup;
	}
	if ((user = (struct ONLINE *)shmat(shmid, NULL, SHM_RDONLY)) == (struct ONLINE *)-1) {
		if (raw_output == 4)
			fputs("{\"error\":\"SHMAT failed\"}\n", stdout);
		else if (!raw_output)
			printf("Error!: (SHMAT) failed...");
		else
			printf("\"ERROR\" \"SHMAT Failed.\"\n");
		exit(1);
	}

	if (shmctl(shmid, IPC_STAT, &ipcbuf) == -1) {
		if (raw_output == 4)
			fputs("{\"error\":\"shmctl failed\"}\n", stdout);
		else
			perror("shmctl");
		exit(EXIT_FAILURE);
	}

	if (argc == 1 && (!raw_output) && strlen(header))
		show(header);

	{
		char *target_user = (user_idx < argc) ? argv[user_idx] : NULL;
		int mode = target_user ? 1 : 0;

		totusers = (ipcbuf.shm_segsz / sizeof(struct ONLINE));
		if (raw_output == 4)
			fputs("{\"users\":[", stdout);
		showusers((totusers > maxusers ? maxusers : totusers), mode, target_user, raw_output);

		if (raw_output == 4) {
			fputs("],", stdout);
			showtotals(raw_output);
		} else if (!target_user || raw_output == 3) {
			showtotals(raw_output);
			if (!raw_output && strlen(footer))
				show(footer);
		} else {
			if (!onlineusers) {
				if (!raw_output)
					printf("\002%s\002 is not online\n", target_user);
				else
					printf("\"ERROR\" \"User %s not online.\"\n", target_user);
			}
#ifndef _WITH_ALTWHO
			else if (!raw_output) {
				printf("\n");
			}
#endif
		}
	}
cleanup:
	if (user && user != (struct ONLINE *)-1)
		shmdt(user);
	buffer_groups(glgroup, gnum);
	if (footer != def_footer)
		free(footer);
	if (header != def_header)
		free(header);
	if (mpaths != def_mpaths)
		free(mpaths);
	if (husers != def_husers)
		free(husers);
	if (hgroups != def_hgroups)
		free(hgroups);
	if (glpath != def_glpath)
		free(glpath);
	if (ipckey != def_ipckey)
		free(ipckey);
	if (glgroup != def_glgroup)
		free(glgroup);
	if (nocase != def_nocase)
		free(nocase);
	if (count_hidden != def_count_hidden)
		free(count_hidden);
	return 0;
}

int
check_path(char *filename)
{
	if (stat(filename, &filestat) != 0)
		return 0;
	return 1;
}

unsigned long 
filesize(char *filename)
{
	char           *file;
	size_t		flen = strlen(glpath) + strlen(filename) + 2;

	file = malloc(flen);
	if (!file)
		return 1;
	snprintf(file, flen, "%s/%s", glpath, filename);
	if (stat(file, &filestat) != 0) {
		if (!strcmp(filename, "")) {
			filestat.st_size = 1;
		} else {
			snprintf(file, flen, "/%s", filename);
			if (stat(file, &filestat) != 0) {
				if (!strcmp(filename, "")) {
					filestat.st_size = 1;
				} else {
					if (debug) {
						fprintf(stderr, "Could not stat file '%s', is glrootpath set correctly in sitewho.conf? (error: %s)\n", file, strerror(errno));
					}
					filestat.st_size = 1;
				}
			}
		}
	}
	free(file);
	return filestat.st_size;
}

char           *
get_g_name(unsigned int gid)
{
	int		n;

	for (n = 0; n < groups; n++) {
		if (group[n]->id == gid)
			return group[n]->name;
	}

	return "NoGroup";
}

int 
strplen(char *strin)
{
	int		n = 0;

	while (isprint(strin[n]) && strin[n])
		n++;

	return n;
}

short int
matchpath(char *instr, char *path)
{
	int pos = 0, c = 0;

	if ( (int)strlen(instr) < 2 || (int)strlen(path) < 2)
		return 0;

	do {
		switch (*instr) {
		case 0:
		case ' ':
			if (pos > 0 && (int)strlen(path) == pos - 1 && *(path + pos - 2) != '/' && *(instr - 1) == '/')
				c = 1;
			if (pos > 0 && !strncmp(instr - pos, path, pos - c)) {
				if (*(instr - 1) == '/')
					return 1;
				if ((int)strlen(path) >= pos) {
					if (*(path + pos) == '/' || *(path + pos) == '\0')
						return 1;
				} else
					return 1;
			}
			c = 0;
			pos = 0;
			break;
		default:
			++pos;
			break;
		}
	} while (*instr++);

	return 0;
}

short int
strcomp(char *instr, char *searchstr)
{
	int	pos = 0, ncase = 0;
	int	k = strlen(searchstr);

	if (!strncasecmp(nocase, "true", 4))
		ncase = 1;

	if ( (int)strlen(instr) == 0 || k == 0)
		return 0;

	do {
		switch (*instr) {
		case 0:
		case ' ':
			if (k == pos) {
				if (ncase == 0 && !strncmp(instr - pos, searchstr, pos)) {
					return 1;
				} else if (ncase == 1 && !strncasecmp(instr - pos, searchstr, pos)) {
					return 1;
				}
			}
			pos = 0;
			break;
		default:
			pos++;
			break;
		}
	} while (*instr++);
	return 0;
}

void 
showusers(int n, int mode, char *ucomp, char raw)
{
	char		status    [64];
	char		online    [64];
	char           *filename = 0;
	char		realfile  [512];
	char		bar       [20];
	struct timeval	tstop;
	double		mb_xfered = 0;
	double		speed  , pct = 0;
	double		my_filesize = 0;
	int		mask;
	int		noshow;
	char		maskchar;
	int		i         , x, m;
	unsigned	hours;
	unsigned char	minutes;
	unsigned	seconds;
	int		json_emitted = 0;

	gettimeofday(&tstop, (struct timezone *)0);

	if (!strncasecmp(count_hidden, "false", 5))
		chidden = 0;

	for (x = 0; x < n; x++) {
		if (!user[x].procid)
			continue;

		/* glftpd-written shm is attached read-only; work on a writable copy and
		 * terminate the string fields so a non-NUL-terminated field cannot over-read */
		struct ONLINE u = user[x];
		char filename_buf[sizeof(u.status)];
		size_t fnlen = sizeof(filename_buf);

		u.username[sizeof(u.username) - 1] = '\0';
		u.tagline[sizeof(u.tagline) - 1] = '\0';
		u.status[sizeof(u.status) - 1] = '\0';
		u.currentdir[sizeof(u.currentdir) - 1] = '\0';

		if (mode > 0 && raw != 3 && (!ucomp || strcmp(ucomp, u.username) != 0))
			continue;

		maskchar = ' ';
		mask = noshow = 0;

		if (strcomp(husers, u.username) || strcomp(hgroups, get_g_name(u.groupid))) {
			if (showall)
				maskchar = '*';
			else
				noshow++;
		}
		if (noshow == 0 && strlen(mpaths)) {
			if (maskchar == ' ' && matchpath(mpaths, u.currentdir)) {
				if (showall)
					maskchar = '*';
				else
					mask++;
			}
		}
		filename = filename_buf;
		filename[0] = '\0';
		const char *jstate = "idle";
		double jspeed = 0.0;
		unsigned long long jbytes = 0;
		unsigned int idle_sec = 0;
		unsigned int online_sec = 0;

		if ((!strncasecmp(u.status, "STOR ", 5) ||
		     !strncasecmp(u.status, "APPE ", 5)) &&
		    u.bytes_xfer) {
			double elapsed = (tstop.tv_sec - u.tstart.tv_sec) * 1. +
					 (tstop.tv_usec - u.tstart.tv_usec) / 1000000.;
			speed = (elapsed > 0.0) ? (u.bytes_xfer / 1024. / elapsed) : 0.0;
			jstate = "upload";
			jspeed = speed;
			jbytes = (unsigned long long)u.bytes_xfer;

			if (debug) {
				printf("DEBUG SPEED INFO: username   = %s\nDEBUG SPEED INFO: time spent = %.2f seconds\nDEBUG SPEED INFO: transfered = %.0f KB\nDEBUG SPEED INFO: speed      = %.2f KB/s\n", u.username, elapsed, (double)(u.bytes_xfer / 1024.), speed);
				}
			if ((!noshow && !mask && !(maskchar == '*')) || chidden) {
				total_up_speed += speed;
				uploads++;
			}
			if (!mask) {
				pct = -1;
				m = strplen(u.status) - 5;
				if (m < 0)
					m = 0;
				if (m < 15 || raw)
					snprintf(filename, fnlen, "%.*s", m, u.status + 5);
				else
					snprintf(filename, fnlen, "%.15s", u.status + m - 10);

				snprintf(bar, sizeof(bar), "?->");
				if (!raw)
					if (speed > threshold) {
						speed = (speed / 1024.0);
						snprintf(status, sizeof(status), "Up: %7.2fMB/s", speed);
					} else {
						snprintf(status, sizeof(status), "Up: %7.0fKB/s", speed);
					}
				else if (raw == 1)
					snprintf(status, sizeof(status), "\"UP\" \"%.0f\"", speed);
				else
					snprintf(status, sizeof(status), "upld|%.0f", speed);

				mb_xfered = u.bytes_xfer * 1.0 / 1024 / 1024;
			}
		} else if ((!strncasecmp(u.status, "RETR ", 5) && u.bytes_xfer)) {
			double elapsed = (tstop.tv_sec - u.tstart.tv_sec) * 1. +
					 (tstop.tv_usec - u.tstart.tv_usec) / 1000000.;
			mb_xfered = 0;

			if (raw != 3) {
				snprintf(realfile, sizeof(realfile), "%s", u.currentdir);

				/*
				 * Dirty way to get around the fact that the buffered
				 * reading will change u.currentdir to not
				 * include filename once it's done reading the entire
				 * file "to memory". This means u.currentdir in
				 * fact will be _currentdir_ and this cannot tell us
				 * a true filesize since it's calculated from
				 * filesize(/site/incoming/path) - w/o filename :(
				 */
				my_filesize = filesize(realfile);
				if (my_filesize < u.bytes_xfer) {
					my_filesize = u.bytes_xfer;
				}
				if (my_filesize <= 0)
					my_filesize = 1;
				pct = (u.bytes_xfer * 1. / my_filesize) * 100;
				i = (int)(15 * u.bytes_xfer * 1. / my_filesize);
				if (i < 0)
					i = 0;
				if (i > 15)
					i = 15;

				bar[i] = 0;

				for (m = 0; m < i; m++)
					bar[m] = 'x';
			}
			speed = (elapsed > 0.0) ? (u.bytes_xfer / 1024. / elapsed) : 0.0;
			jstate = "download";
			jspeed = speed;
			jbytes = (unsigned long long)u.bytes_xfer;

			if (debug) {
				printf("DEBUG SPEED INFO: username   = %s\nDEBUG SPEED INFO: time spent = %.2f seconds\nDEBUG SPEED INFO: transfered = %.0f KB\nDEBUG SPEED INFO: speed      = %.2f KB/s\n", u.username, elapsed, (double)(u.bytes_xfer / 1024.), speed);
				}

			if ((!noshow && !mask && !(maskchar == '*')) || chidden) {
				total_dn_speed += speed;
				downloads++;
			}
			m = strplen(u.status) - 5;
			if (m < 0)
				m = 0;
			if (!mask) {
				if (m < 15 || raw)
					snprintf(filename, fnlen, "%.*s", m, u.status + 5);
				else
					snprintf(filename, fnlen, "%.15s", u.status + m - 10);

				if (!raw)
					if (speed > threshold) {
						speed = (speed / 1024.0);
						snprintf(status, sizeof(status), "Dn: %7.2fMB/s", speed);
					} else {
						snprintf(status, sizeof(status), "Dn: %7.0fKB/s", speed);
					}
				else if (raw == 1)
					snprintf(status, sizeof(status), "\"DN\" \"%.1f\"", speed);
				else
					snprintf(status, sizeof(status), "dnld|%.1f", speed);
			}
		} else {
			pct = *bar = *filename = hours = minutes = mb_xfered = 0;
			seconds = (tstop.tv_sec > u.tstart.tv_sec) ? (unsigned)(tstop.tv_sec - u.tstart.tv_sec) : 0;
			hours = seconds / 3600;
			seconds %= 3600;
			minutes = (unsigned char)(seconds / 60);
			seconds %= 60;
			idle_sec = (hours * 3600) + (minutes * 60) + seconds;
			jstate = ((int)idle_sec > idle_barrier) ? "idle" : "browse";
			if ((!noshow && !mask && !(maskchar == '*')) || chidden) {
				if ((int)idle_sec > idle_barrier)
					idlers++;
				else
					browsers++;
			}
			if (!raw)
				snprintf(status, sizeof(status), "Idle: %02d:%02d:%02d", hours, minutes, seconds);
			else if (raw == 1)
				snprintf(status, sizeof(status), "\"ID\" \"%d\"", (hours * 60 * 60) + (minutes * 60) + seconds);
			else
				snprintf(status, sizeof(status), "idle|%02d:%02d:%02d", hours, minutes, seconds);
		}

		hours = minutes = 0;
		online_sec = (tstop.tv_sec > u.login_time) ? (unsigned)(tstop.tv_sec - u.login_time) : 0;
		seconds = online_sec;
		hours = seconds / 3600;
		seconds %= 3600;
		minutes = (unsigned char)(seconds / 60);
		seconds %= 60;
		snprintf(online, sizeof(online), "%02d:%02d:%02d", hours, minutes, seconds);

		if (raw == 4) {
			if (mode == 0 || (ucomp && !strcmp(ucomp, u.username))) {
				if (showall || (!noshow && !mask && !(maskchar == '*'))) {
					if (json_emitted++)
						putchar(',');
					fputs("{\"username\":", stdout);
					json_print_str(u.username);
					fputs(",\"group\":", stdout);
					json_print_str(get_g_name(u.groupid));
					fputs(",\"tagline\":", stdout);
					json_print_str(u.tagline);
					printf(",\"pid\":%lld,\"masked\":%s,\"state\":",
					       (long long)u.procid,
					       (maskchar == '*') ? "true" : "false");
					json_print_str(jstate);
					printf(",\"speed_kbps\":%.1f,\"idle_seconds\":%u,\"online_seconds\":%u,\"online\":",
					       json_finite(jspeed), idle_sec, online_sec);
					json_print_str(online);
					printf(",\"bytes_xfer\":%llu,\"mb_xfered\":%.1f,\"percent\":",
					       jbytes, json_finite((double)jbytes / (1024.0 * 1024.0)));
					if (!strcmp(jstate, "download"))
						printf("%.1f", json_finite(pct));
					else
						fputs("null", stdout);
					fputs(",\"filename\":", stdout);
					json_print_str(filename);
					fputs(",\"currentdir\":", stdout);
					json_print_str(u.currentdir);
					putchar('}');
				}
				if ((!noshow && !mask && !(maskchar == '*')) || chidden)
					onlineusers++;
			}
		} else if (mode == 0 && raw != 3 ) {
			if (!raw && (showall || (!noshow && !mask && !(maskchar == '*')))) {
				if (mb_xfered)
					printf("|%1c%-16.16s/%-10.10s | %-15s | XFER: %13.1fMB |\n", maskchar, u.username, get_g_name(u.groupid), status, mb_xfered);
				else
					printf("|%1c%-16.16s/%-10.10s | %-15s | %3.0f%%: %-15.15s |\n", maskchar, u.username, get_g_name(u.groupid), status, pct, bar);

				printf("| %-27.27s | since %8.8s  | file: %-15.15s |\n", u.tagline, online, filename);
				printf("+-----------------------------------------------------------------------+\n");
			} else if (raw == 1 && (showall || (!noshow && !mask && !(maskchar == '*')))) {
				/*
				 * Maskeduser / Username / GroupName / Status
				 * / TagLine / Online / Filename / Part
				 * up/down-loaded / Current dir / PID
				 */
				printf("\"USER\" \"%1c\" \"%s\" \"%s\" %s \"%s\" \"%s\" \"%s\" \"%.1f%s\" \"%s\" \"%d\"\n", maskchar, u.username, get_g_name(u.groupid), status, u.tagline, online, filename, (pct >= 0 ? pct : mb_xfered), (pct >= 0 ? "%" : "MB"), u.currentdir, u.procid);
			} else if (showall || (!noshow && !mask && !(maskchar == '*'))) {
				printf("%s|%s|%s|%s|%s\n", u.username, get_g_name(u.groupid), u.tagline, status, filename);
			}
			if ((!noshow && !mask && !(maskchar == '*')) || chidden) {
				onlineusers++;
			}
		} else if (raw == 3) {
			if ((!noshow && !mask && !(maskchar == '*')) || chidden) {
				onlineusers++;
			}
		} else if (!strcmp(ucomp, u.username)) {
#ifdef _WITH_ALTWHO
			if (!raw && (showall || (!noshow && !mask && !(maskchar == '*')))) {
				if (mb_xfered)
					printf("%s : %1c%s/%s has xfered %.1fMB of %s and has been online for %8.8s.\n", status, maskchar, u.username, get_g_name(u.groupid), mb_xfered, filename, online);
				else if (strcmp(filename, ""))
					printf("%s : %1c%s/%s has xfered %.0f%% of %s and has been online for %8.8s.\n", status, maskchar, u.username, get_g_name(u.groupid), pct, filename, online);
				else
					printf("%s : %1c%s/%s has been online for %8.8s.\n", status, maskchar, u.username, get_g_name(u.groupid), online);
			} else if (raw == 1 && (showall || (!noshow && !mask && !(maskchar == '*')))) {
				printf("\"USER\" \"%1c\" \"%s\" \"%s\" %s \"%s\" \"%s\" \"%s\" \"%.1f%s\" \"%s\" \"%d\"\n", maskchar, u.username, get_g_name(u.groupid), status, u.tagline, online, filename, (pct >= 0 ? pct : mb_xfered), (pct >= 0 ? "%" : "MB"), u.currentdir, u.procid);
			} else if (showall || (!noshow && !mask && !(maskchar == '*'))) {
				printf("%s|%s|%s|%s|%s\n", u.username, get_g_name(u.groupid), u.tagline, status, filename);
			}
#else
			if (!onlineusers) {
				if (!raw && (showall || (!noshow && !mask && !(maskchar == '*'))))
					printf("\002%s\002 - %s", u.username, status);
				else if (raw == 1 && (showall || (!noshow && !mask && !(maskchar == '*'))))
					printf("\"USER\" \"%s\" %s", u.username, status);
				else if (showall || (!noshow && !mask && !(maskchar == '*')))
					printf("\002%s\002 - %s", u.username, status);
			} else {
				if (!raw && (showall || (!noshow && !mask && !(maskchar == '*'))))
					printf(" - %s", status);
				else if (raw == 1 && (showall || (!noshow && !mask && !(maskchar == '*'))))
					printf("\"USER\" \"\" %s", status);
				else if (showall || (!noshow && !mask && !(maskchar == '*')))
					printf(" - %s", status);
			}
#endif
			if (!noshow && !mask && !(maskchar == '*'))
				onlineusers++;
			else if (chidden)
				onlineusers++;

		}
	}
}

/* COMPARE USERFLAGS ON CHECKFLAGS */
short 
compareflags(char *flags, char *checkflags)
{
	unsigned int	n1 = 0, n2 = 0;
	char           *userflags;

	userflags = (flags != NULL ? flags : "3");

	for (n1 = 0; n1 < strlen(userflags); n1++) {
		for (n2 = 0; n2 < strlen(checkflags); n2++) {
			if (*(userflags + n1) == *(checkflags + n2))
				return 1;
		}
	}
	return 0;
}

/* READ CONFIGURATION FILE */
void 
readconfig(char *arg)
{
	char           *buf, *tmp;
	FILE           *cfgfile;
	size_t		nread;
	int		n         , b_w = 0,	/* Beginning of second word */
			e_c = 0,/* Position of equal char */
			e_w = 0,/* End of first word */
			l_b = 0;/* Beginning of the line */

	n = strlen(arg);
	while (arg[n] != '/' && n > 0)
		n--;

	if (n == 0) {
		tmp = malloc(18);
		if (!tmp)
			exit(1);
		snprintf(tmp, 18, "/bin/sitewho.conf");
	} else {
		tmp = malloc(n + 14);
		if (!tmp)
			exit(1);
		snprintf(tmp, n + 14, "%.*s/sitewho.conf", n, arg);
	}

	if ((cfgfile = fopen(tmp, "r")) == NULL) {
		printf("Config file does not exist (%s)\n", tmp);
		free(tmp);
		exit(0);
	}
	if (fstat(fileno(cfgfile), &filestat) == -1 || filestat.st_size <= 0 || filestat.st_size > 1024 * 1024) {
		printf("Config file does not exist (%s)\n", tmp);
		fclose(cfgfile);
		free(tmp);
		exit(0);
	}
	if ((buf = malloc((size_t)filestat.st_size)) == NULL) {
		printf("Out of memory reading %s\n", tmp);
		fclose(cfgfile);
		free(tmp);
		exit(0);
	}
	*buf = 0;
	nread = fread(buf, 1, (size_t)filestat.st_size, cfgfile);
	fclose(cfgfile);
	if (nread == 0) {
		printf("Failed to fread() %s: %s\n", tmp, strerror(errno));
		free(tmp);
		free(buf);
		return;
	}
	free(tmp);

	for (n = 0; n < (int)nread; n++) {
		switch (*(buf + n)) {
		case '\n':
			if (b_w > l_b && e_w > l_b && b_w > e_c && n >= b_w) {
				size_t keylen = (size_t)(e_w - l_b);
				size_t vlen = (size_t)(n - b_w);
				tmp = malloc(vlen + 1);
				if (!tmp)
					break;
				memcpy(tmp, buf + b_w, vlen);
				tmp[vlen] = 0;

#define KEY_EQ(lit) (keylen == sizeof(lit) - 1 && !memcmp(buf + l_b, (lit), sizeof(lit) - 1))
#define SET_STR(dst) do { free(dst); (dst) = tmp; } while (0)
				if (KEY_EQ("headerfile"))
					SET_STR(header);
				else if (KEY_EQ("footerfile"))
					SET_STR(footer);
				else if (KEY_EQ("maskeddirectories"))
					SET_STR(mpaths);
				else if (KEY_EQ("hiddenusers"))
					SET_STR(husers);
				else if (KEY_EQ("hiddengroups"))
					SET_STR(hgroups);
				else if (KEY_EQ("glrootpath"))
					SET_STR(glpath);
				else if (KEY_EQ("ipc_key"))
					SET_STR(ipckey);
				else if (KEY_EQ("grp_path"))
					SET_STR(glgroup);
				else if (KEY_EQ("case_insensitive"))
					SET_STR(nocase);
				else if (KEY_EQ("count_hidden"))
					SET_STR(count_hidden);
				else {
					if (KEY_EQ("seeallflags"))
						showall = compareflags(getenv("FLAGS"), tmp);
					else if (KEY_EQ("maxusers"))
						maxusers = atoi(tmp);
					else if (KEY_EQ("idle_barrier"))
						idle_barrier = atoi(tmp);
					else if (KEY_EQ("speed_threshold"))
						threshold = atoi(tmp);
					else if (KEY_EQ("debug"))
						debug = atoi(tmp);
					free(tmp);
				}
#undef SET_STR
#undef KEY_EQ
			}
			l_b = n + 1;
			b_w = 0;
			e_c = 0;
			break;
		case '=':
			if (!e_c && !b_w) {
				if (e_w <= l_b)
					e_w = n;
				e_c = n;	/* Only one '=' char per line
						 * counts */
				b_w = n + 1;
			}
			break;
		case '\t':
		case ' ':
			if (l_b == n)
				l_b++;	/* Remove spaces from beginning of
					 * the line */
			else if (e_w <= l_b)
				e_w = n;	/* End of first word */
			else if (e_c)
				b_w = n + 1;	/* Beginning of second word */
			break;
		default:
			e_c = 0;
		}
	}
	free(buf);

	if (debug) {
		printf("DEBUG: glversion=\"%d\"\nDEBUG: header=\"%s\"\nDEBUG: footer=\"%s\"\nDEBUG: mpaths=\"%s\"\nDEBUG: husers=\"%s\"\nDEBUG: hgroups=\"%s\"\nDEBUG: glpath=\"%s\"\nDEBUG: ipckey=\"%s\"\nDEBUG: glgroup=\"%s\"\nDEBUG: nocase=\"%s\"\nDEBUG: count_hidden=\"%s\"\nDEBUG: showall=\"%d\"\nDEBUG: maxusers=\"%d\"\nDEBUG: idle_barrier=\"%d\"\nDEBUG: threshold=\"%d\"\n",
		       glversion,
		       header ? header : "(unset)",
		       footer ? footer : "(unset)",
		       mpaths ? mpaths : "(unset)",
		       husers ? husers : "(unset)",
		       hgroups ? hgroups : "(unset)",
		       glpath ? glpath : "(unset)",
		       ipckey ? ipckey : "(unset)",
		       glgroup ? glgroup : "(unset)",
		       nocase ? nocase : "(unset)",
		       count_hidden ? count_hidden : "(unset)",
		       showall, maxusers, idle_barrier, threshold);
	}

//	if (filesize("") == 1)
//		*glpath = 0;
}

/* PRINT FILE */
void 
show(char *filename)
{
	int		fd        , n;
	char		buf       [128];
	char           *fname = 0;

	size_t flen = strlen(glpath) + strlen(filename) + 2;
	fname = malloc(flen);
	if (!fname)
		return;
	snprintf(fname, flen, "%s/%s", glpath, filename);
	if (!check_path(fname))
		snprintf(fname, flen, "/%s", filename);

	if ((fd = open(fname, O_RDONLY)) != -1) {
		while ((n = read(fd, buf, sizeof(buf))) > 0)
			printf("%.*s", n, buf);
		close(fd);
	} else {
		snprintf(fname, flen, "/%s", filename);
		if ((fd = open(fname, O_RDONLY)) != -1) {
			while ((n = read(fd, buf, sizeof(buf))) > 0)
				printf("%.*s", n, buf);
			close(fd);
		}
	}
	free(fname);
}

/* SHOW TOTALS */
void 
showtotals(char raw)
{
	if (!raw) {
		if ((total_up_speed > threshold) || (total_dn_speed > threshold)) {
			total_up_speed = (total_up_speed / 1024);
			total_dn_speed = (total_dn_speed / 1024);
			printf("| Up: %2i / %7.2fMB/s | Dn: %2i / %7.2fMB/s | Total: %2i / %7.2fMB/s |\n", uploads, total_up_speed, downloads, total_dn_speed, uploads + downloads, total_up_speed + total_dn_speed);
		} else {
			printf("| Up: %2i / %7.0fKB/s | Dn: %2i / %7.0fKB/s | Total: %2i / %7.0fKB/s |\n", uploads, total_up_speed, downloads, total_dn_speed, uploads + downloads, total_up_speed + total_dn_speed);
		}
		printf("| Currently %2i of %2i users are online...                                |\n", onlineusers, maxusers);
	} else if (raw == 1) {
		/*
		 * UpUsers / UpSpeed / DnUsers / DnSpeed / TotalUsers /
		 * TotalSpeed
		 */
		printf("\"STATS\" \"%i\" \"%.1f\" \"%i\" \"%.1f\" \"%i\" \"%.1f\"\n", uploads, total_up_speed, downloads, total_dn_speed, uploads + downloads, total_up_speed + total_dn_speed);
		/* } else { */
		/*
		 * upld | UpUsers | UpSpeed | dnld | DnUsers |DnSpeed | total
		 * | TotalUsers | TotalSpeed | online | OnlineUsers |
		 * MaxUsers
		 */
		/*
		 * printf("upld|%3i|%7.1f|dnld|%3i|%7.1f|total%3i|%7.1f|online
		 * |%2i|%2i\n", uploads, total_up_speed, downloads,
		 * total_dn_speed, uploads + downloads, total_up_speed +
		 * total_dn_speed, onlineusers, maxusers);
		 */
	} else if (raw == 3) {
		printf("%i %.1f %i %.1f %i %.1f %i %i %i %i\n", uploads, total_up_speed, downloads, total_dn_speed, uploads + downloads, total_up_speed + total_dn_speed, browsers, idlers, onlineusers, maxusers);
	} else if (raw == 4) {
		printf("\"totals\":{\"uploads\":%i,\"upload_speed_kbps\":%.1f,\"downloads\":%i,\"download_speed_kbps\":%.1f,\"transfers\":%i,\"total_speed_kbps\":%.1f,\"browsers\":%i,\"idlers\":%i,\"online\":%i,\"max_users\":%i}}\n",
		       uploads, json_finite(total_up_speed),
		       downloads, json_finite(total_dn_speed),
		       uploads + downloads, json_finite(total_up_speed + total_dn_speed),
		       browsers, idlers, onlineusers, maxusers);
	}
}

/* Buffer groups file */
int 
buffer_groups(char *groupfile, int setfree)
{
	char           *f_buf, *g_name, *f_name;
	long		f, n = 0, m, f_size, g_id, g_n_size, l_start = 0;

	if (setfree) {
		for (n = 0; n < setfree; n++) {
			free(group[n]->name);
			free(group[n]);
		}
		free(group);
		return 0;
        }

	size_t fnlen = strlen(glpath) + strlen(groupfile) + 2;
	ssize_t nread;

	f_name = malloc(fnlen);
	if (!f_name)
		return 0;
	snprintf(f_name, fnlen, "%s/%s", glpath, groupfile);
	if (!check_path(f_name))
		snprintf(f_name, fnlen, "/%s", groupfile);
	f = open(f_name, O_RDONLY | O_NONBLOCK);
	if (f == -1 || fstat(f, &filestat) != 0 || !S_ISREG(filestat.st_mode) || filestat.st_size <= 0) {
		if (f != -1)
			close(f);
		free(f_name);
		return 0;
	}
	f_size = filestat.st_size;
	f_buf = malloc(f_size);
	if (!f_buf) {
		close(f);
		free(f_name);
		return 0;
	}
	long total = 0;
	while (total < f_size) {
		nread = read(f, f_buf + total, f_size - total);
		if (nread < 0) {
			if (errno == EINTR)
				continue;
			printf("Failed to read() %s: %s\n", f_name, strerror(errno));
			break;
		}
		if (nread == 0)
			break;
		total += nread;
	}
	if (total <= 0) {
		close(f);
		free(f_buf);
		free(f_name);
		return 0;
	}
	f_size = total;

	for (n = 0; n < f_size; n++)
		if (f_buf[n] == '\n')
			GROUPS++;
	if (GROUPS <= 0) {
		close(f);
		free(f_buf);
		free(f_name);
		return 0;
	}
	group = malloc(GROUPS * sizeof(struct GROUP *));
	if (!group) {
		close(f);
		free(f_buf);
		free(f_name);
		return 0;
	}

	for (n = 0; n < f_size; n++) {
		if (f_buf[n] == '\n') {
			f_buf[n] = 0;
			m = l_start;
			while (m < n && f_buf[m] != ':')
				m++;
			if (m != l_start) {
				f_buf[m] = 0;
				g_name = f_buf + l_start;
				g_n_size = m - l_start;
				m = n;
				while (m > l_start && f_buf[m] != ':')
					m--;
				f_buf[m] = 0;
				while (m > l_start && f_buf[m] != ':')
					m--;
				if (m != n && groups < GROUPS) {
					g_id = atoi(f_buf + m + 1);
					group[groups] = malloc(sizeof(struct GROUP));
					if (group[groups]) {
						group[groups]->name = malloc(g_n_size + 1);
						if (group[groups]->name) {
							memcpy(group[groups]->name, g_name, g_n_size);
							group[groups]->name[g_n_size] = '\0';
							group[groups]->id = g_id;
							groups++;
						} else {
							free(group[groups]);
						}
					}
				}
			}
			l_start = n + 1;
		}
	}

	close(f);
	free(f_buf);
	free(f_name);
	return groups;
}

