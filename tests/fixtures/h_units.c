/* Unit regressions for memory-safety fixes that are hard to reach through a whole
 * zipscript run.  "h_units NAME" runs one check and prints RESULT:PASS or
 * RESULT:FAIL; memory errors are caught by ASan/UBSan, the harness is built with
 * -Dmark_file_as_bad=TRUE -Dmessage_store_in_mirror=TRUE and -Wl,--wrap=update_lock. */
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "zsfunctions.h"
#include "convert.h"
#include "stats.h"
#include "dizreader.h"
#include "mp3info.h"
#include "race-file.h"
#include "complete.h"
#include "multimedia.h"

extern char output[2048];

/* get_stats() takes the race lock; there is no race in a unit test */
int __wrap_update_lock(struct VARS *v, unsigned int c, unsigned int d)
{
	(void)v; (void)c; (void)d;
	return 1;
}

static int check(int cond, const char *what)
{
	printf("RESULT:%s %s\n", cond ? "PASS" : "FAIL", what);
	return cond ? 0 : 1;
}

static void put(const char *name, const char *data)
{
	FILE *f = fopen(name, "w");
	fputs(data, f);
	fclose(f);
}

/* many racers with long names: announce text and racer lists must stay in bounds */
static int t_racers(void)
{
	static struct VARS v;
	static struct USERINFO u[60], *ui[60];
	static struct GROUPINFO gr, *gi[1];
	int i;

	strcpy(gr.name, "GRP"); gi[0] = &gr;
	for (i = 0; i < 60; i++) {
		ui[i] = &u[i];
		snprintf(u[i].name, sizeof(u[i].name), "racer%02dxxxxxxxxxxxxxx", i);
		u[i].bytes = 1000 - i; u[i].files = 1; u[i].speed = 1000;
	}
	v.total.users = 60; v.total.groups = 1; v.total.size = 60000; v.total.files = 60;
	strcpy(v.user.name, u[0].name);
	sortstats(&v, ui, gi);
	if (check(strlen(v.misc.racer_list) < sizeof(v.misc.racer_list) &&
	    strlen(v.misc.total_racer_list) < sizeof(v.misc.total_racer_list), "racer lists bounded"))
		return 1;
	convert(&v, ui, gi, "%R %B %R %B");
	if (check(strlen(output) == sizeof(output) - 1, "long announce truncated to output[]"))
		return 1;
	return check(!strcmp(convert(&v, ui, gi, "%% abc %u"), "% abc 60"), "normal announce unchanged");
}

/* a second .sfv just over 4 GiB: its size used to wrap to a tiny allocation */
static int t_sfv4g(void)
{
	static struct VARS v;
	int fd = open("big.sfv", O_CREAT | O_WRONLY | O_TRUNC, 0644);

	if (fd == -1 || ftruncate(fd, 4294967400LL) == -1)
		return check(0, "create sparse 4 GiB sfv");
	close(fd);
	strcpy(v.file.name, "big.sfv");
	v.file.size = 4294967400LL;
	readsfv_ffile(&v);
	unlink("big.sfv");
	return check(v.total.files == 0, "oversized sfv refused");
}

/* file_id.diz of exactly the read-buffer size, ending in a partial pattern */
static int t_diz(void)
{
	char buf[4097];
	int n;

	memset(buf, 'x', 4093); strcpy(buf + 4093, "[01");
	put("file_id.diz", buf);
	read_diz();
	put("file_id.diz", "some release [01/15]\n");
	n = read_diz();
	unlink("file_id.diz");
	return check(n == 15, "diz disk count still read");
}

/* reserved and free-format MPEG bitrate indexes have no table entry */
static int t_bitrate(void)
{
	mp3header h;

	memset(&h, 0, sizeof(h));
	h.layer = 1; h.version = 1;
	h.bitrate = 15;
	if (check(header_bitrate(&h) == 0, "reserved bitrate index rejected"))
		return 1;
	h.bitrate = 9;
	return check(header_bitrate(&h) == 128, "bitrate index 9 is 128 kbps");
}

/* mark_as_bad() on a name with no room left for ".bad" */
static int t_markbad(void)
{
	char name[256];
	int kept, marked;

	memset(name, 'n', 252); name[252] = '\0';
	put(name, "x");
	mark_as_bad(name);
	kept = access(name, F_OK) == 0;
	unlink(name);
	put("short.r00", "x");
	mark_as_bad("short.r00");
	marked = access("short.r00.bad", F_OK) == 0;
	unlink("short.r00.bad");
	return check(kept && marked, "long name left alone, short name marked .bad");
}

/* get_stats() on a userfile whose first line is empty */
static int t_getstats(const char *userfiles)
{
	static struct VARS v;
	char path[PATH_MAX];

	snprintf(path, sizeof(path), "%s/zz-emptyline", userfiles);
	put(path, "\nDAYUP 1 2\nWKUP 1 2 777\n");
	get_stats(&v, NULL);
	unlink(path);
	return check(1, "userfile with an empty first line read");
}

/* get_first_filename_from_sfvdata() on an empty sfvdata file */
static int t_sfvdata(void)
{
	char *f;

	put("sfvdata", "");
	f = get_first_filename_from_sfvdata("sfvdata");
	unlink("sfvdata");
	return check(f == NULL, "empty sfvdata gives no file name");
}

/* create_missing() when "<name>-missing" can't be created (a directory is in the way) */
static int t_missing(void)
{
	mkdir("blocked-missing", 0755);
	create_missing("blocked");
	rmdir("blocked-missing");
	return check(1, "unwritable -missing marker skipped");
}

/* matchpath() on a path list that starts with a space */
static int t_matchpath(void)
{
	char *list = strdup(" /site/test/");
	short r = matchpath(list, "/site/test/Rel");

	free(list);
	return check(r == 1, "path list with a leading space still matches");
}

/* writetop(): the group toplist outgrows its first FILE_MAX buffer */
static int t_writetop(void)
{
	static GLOBAL g;
	static struct USERINFO u[12], *ui[12];
	static struct GROUPINFO gr[12], *gi[12];
	int i;

	for (i = 0; i < 12; i++) {
		ui[i] = &u[i]; gi[i] = &gr[i];
		snprintf(u[i].name, sizeof(u[i].name), "user%02dxxxxxxxxxxxxxxxx", i);
		snprintf(gr[i].name, sizeof(gr[i].name), "group%02dxxxxxxxxxxxxxxx", i);
		u[i].bytes = gr[i].bytes = 1000000000000000LL - i;
		u[i].files = gr[i].files = gr[i].users = 1;
		u[i].speed = gr[i].speed = 1000;
		u[i].pos = gr[i].pos = i;
	}
	g.ui = ui; g.gi = gi;
	g.v.total.users = g.v.total.groups = 12;
	g.v.total.size = 12000000000000000LL;
	g.v.misc.write_log = 1;
	writetop(&g, 1);
	return check(1, "toplists written after buffer growth");
}

/* create_dirlist(): two group-dir names that fill the list to exactly limit-1 bytes */
static int t_dirlist(void)
{
	char *list = malloc(64);
	char name[40];
	size_t n;

	mkdir("gd", 0755);
	memset(name, 'a', 31); name[31] = '\0';
	snprintf(list, 64, "gd/%s", name); mkdir(list, 0755);
	memset(name, 'b', 32); name[32] = '\0';
	snprintf(list, 64, "gd/%s", name); mkdir(list, 0755);
	memset(list, 0, 64);
	create_dirlist("gd/", list, 64);
	n = strlen(list);
	free(list);
	return check(n < 64, "affil list terminated inside its buffer");
}

/* findfileextsub(): the returned name must outlive the closed DIR */
static int t_extsub(void)
{
	char *name, types[] = "avi", subs[] = "sample";
	FILE *f;

	mkdir("sample", 0755);
	if ((f = fopen("sample/clip.avi", "w")))
		fclose(f);
	name = findfileextsub(".", types, subs);
	return check(name && !strcmp(name, "clip.avi"), "sample name readable after the scan");
}

/* avinfo(): a short read of the avih header.  The old code seeked back and parsed on
 * from earlier in the file; this layout makes that land on a "LIST movi" chunk, which
 * ends the parse and reports whatever avih held - stack garbage.  Run it on a plain
 * (non-ASan) build: ASan's stack layout hides the leak. */
static void dirty_stack(void)
{
	volatile char junk[16384];

	memset((char *)junk, 0x41, sizeof(junk));
}

static int t_avi(void)
{
	static struct VIDEO vi;
	static const unsigned char avi[80] =
		"RIFF\x48\x00\x00\x00" "AVI "
		"JUNK\x28\x00\x00\x00" "\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
		"\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
		"avih\x2c\x00\x00\x00" "LIST\x04\x00\x00\x00" "movi";
	FILE *f = fopen("short.avi", "wb");

	fwrite(avi, 1, sizeof(avi), f);
	fclose(f);
	dirty_stack();
	avinfo("short.avi", &vi);
	unlink("short.avi");
	printf("width=%d height=%d\n", vi.width, vi.height);
	return check(vi.width == 0 && vi.height == 0, "short avih read reports no dimensions");
}

/* lenient_compare(): '.' vs '_' in either name are equivalent (b[0] was tested as a[0]) */
static int t_lenient(void)
{
	char a[] = "rel.r00", b[] = "rel_r00";

	return check(lenient_compare(a, b) && lenient_compare(b, a), "lenient sfv match treats . and _ alike");
}

/* unpad(): an empty ID3 field used to read string[-1] */
static int t_unpad(void)
{
	char e[] = "", t[] = "abc  \t";

	unpad(e);
	unpad(t);
	return check(!*e && !strcmp(t, "abc"), "unpad on empty and padded strings");
}

/* convert(): a reverse range wider than the group list, and a trailing '%' */
static int t_convrange(void)
{
	static struct VARS v;
	static struct USERINFO u[2], *ui[2];
	static struct GROUPINFO g[2], *gi[2];
	int i;

	for (i = 0; i < 2; i++) {
		ui[i] = &u[i]; gi[i] = &g[i]; g[i].pos = i;
		snprintf(u[i].name, sizeof(u[i].name), "u%d", i);
		snprintf(g[i].name, sizeof(g[i].name), "G%d", i);
	}
	v.total.users = 2; v.total.groups = 2;
	convert(&v, ui, gi, "%c-5|%C-5|");
	if (check(strlen(output) < sizeof(output), "reverse range wider than the list stays in bounds"))
		return 1;
	return check(!strcmp(convert(&v, ui, gi, "end%"), "end"), "trailing % stops at the terminator");
}

/* filebanned_match(): CRLF lists and a last line without a newline */
static int t_banned(void)
{
	char old[4096] = "";
	size_t n = 0;
	FILE *f = fopen(banned_filelist, "r");
	int r;

	if (f) { n = fread(old, 1, sizeof(old), f); fclose(f); }
	put(banned_filelist, "*.crlf\r\n*.last");
	r = filebanned_match("a.crlf") && filebanned_match("a.last") && !filebanned_match("a.las");
	f = fopen(banned_filelist, "w");
	fwrite(old, 1, n, f);
	fclose(f);
	return check(r, "banned list with CRLF and no trailing newline");
}

/* extractDirname(): a root-level path used to leave dirname unset */
static int t_dirname(void)
{
	char d[64] = "unset";

	extractDirname(d, "/foo");
	return check(!strcmp(d, "foo"), "extractDirname(\"/foo\") gives foo");
}

/* complete() with message_store_in_mirror on: a preexisting .message (regular
 * file or stale symlink) must be replaced by a symlink into storage. */
static int t_mirror(void)
{
	static GLOBAL g;
	static struct USERINFO u, *ui[1];
	static struct GROUPINFO gr, *gi[1];
	struct stat st;
	char mirror[PATH_MAX], linkdest[PATH_MAX];
	ssize_t n;
	pid_t pid;
	int status = 0, ok1, ok2;

	strcpy(u.name, "racer"); u.files = 1; u.bytes = 1000; u.speed = 1000;
	strcpy(gr.name, "GRP"); gr.files = 1; gr.bytes = 1000; gr.users = 1;
	ui[0] = &u; gi[0] = &gr;
	g.ui = ui; g.gi = gi;
	g.v.total.users = g.v.total.groups = 1;
	g.v.total.files = 1; g.v.total.size = 1000;
	strcpy(g.l.path, "/mirror-test-rel");
	g.l.incomplete = "(incomplete)-mirror-test-rel";

	maketempdir(g.l.path);
	snprintf(mirror, sizeof(mirror), storage "/%s/%s", g.l.path, message_file_name);

	/* case 1: regular local .message already present */
	unlink(message_file_name);
	put(message_file_name, "old local");
	complete(&g, 0);
	n = readlink(message_file_name, linkdest, sizeof(linkdest) - 1);
	if (n >= 0) linkdest[n] = '\0';
	ok1 = lstat(message_file_name, &st) == 0 && S_ISLNK(st.st_mode) &&
	      n > 0 && !strcmp(linkdest, mirror) &&
	      stat(mirror, &st) == 0 && st.st_size > 0;
	if (check(ok1, "preexisting regular .message replaced by mirror symlink")) {
		unlink(message_file_name);
		unlink(mirror);
		return 1;
	}

	/* case 2: stale symlink pointing elsewhere (e.g. after rename/unnuke);
	 * run in a child so a failing fopen()->exit(1) is caught as RESULT:FAIL. */
	unlink(message_file_name);
	if (symlink("/nonexistent/old-mirror/.message", message_file_name) != 0)
		return check(0, "create stale symlink");
	pid = fork();
	if (pid == 0) {
		complete(&g, 0);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0)
		return check(0, "waitpid for stale symlink complete()");
	n = readlink(message_file_name, linkdest, sizeof(linkdest) - 1);
	if (n >= 0) linkdest[n] = '\0';
	ok2 = WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
	      lstat(message_file_name, &st) == 0 && S_ISLNK(st.st_mode) &&
	      n > 0 && !strcmp(linkdest, mirror) &&
	      stat(mirror, &st) == 0 && st.st_size > 0;

	unlink(message_file_name);
	unlink(mirror);
	return check(ok2, "stale .message symlink replaced by mirror symlink");
}

/* convert(): %p must not round up to 100% while files are still missing */
static int t_convpct(void)
{
	static struct VARS v;
	static struct USERINFO u, *ui[1];
	static struct GROUPINFO g, *gi[1];

	ui[0] = &u; gi[0] = &g;
	v.total.files = 200; v.total.files_missing = 1;
	if (check(!strcmp(convert(&v, ui, gi, "%3.0p"), " 99"), "199/200 rounds to 99, not 100"))
		return 1;
	if (check(!strcmp(convert(&v, ui, gi, "%5.1p"), " 99.5"), "199/200 keeps 99.5 with 1 decimal"))
		return 1;
	v.total.files = 2000; v.total.files_missing = 1;
	if (check(!strcmp(convert(&v, ui, gi, "%5.1p"), " 99.9"), "1999/2000 rounds to 99.9, not 100.0"))
		return 1;
	v.total.files = 200; v.total.files_missing = 0;
	if (check(!strcmp(convert(&v, ui, gi, "%3.0p"), "100"), "200/200 reaches 100"))
		return 1;
	v.total.files = 3; v.total.files_missing = 1;
	if (check(!strcmp(convert(&v, ui, gi, "%3.0p"), " 67"), "2/3 keeps normal rounding"))
		return 1;
	v.total.files = 0; v.total.files_missing = 0;
	return check(!strcmp(convert(&v, ui, gi, "%3.0p"), "  0"), "0/0 yields 0 instead of nan");
}

/* convert() / convert_group(): %b must not truncate 64-bit byte counts */
static int t_convbytes(void)
{
	static struct VARS v;
	static struct USERINFO u, *ui[1];
	static struct GROUPINFO gr, *gi[1];

	ui[0] = &u; gi[0] = &gr;
	v.total.size = 5368709120LL;
	if (check(!strcmp(convert(&v, ui, gi, "%b"), "5368709120"), "convert() %b preserves 5 GiB"))
		return 1;
	gr.bytes = 3221225472LL;
	if (check(!strcmp(convert_group(&v, &gr, "%b", 0), "3221225472"), "convert_group() %b preserves 3 GiB"))
		return 1;
	gr.bytes = 5368709120LL;
	return check(!strcmp(convert_group(&v, &gr, "%b", 0), "5368709120"), "convert_group() %b preserves 5 GiB");
}

static int child_status(int rc, int sig)
{
	int status = -1;
	pid_t pid = fork();

	if (pid == 0) {
		if (sig)
			raise(sig);
		_exit(rc);
	}
	if (pid > 0)
		waitpid(pid, &status, 0);
	return status;
}

/* unzip_status_ok(): allow_error2_in_unzip checks unzip's exit code, not errno */
static int t_unzipok(void)
{
	int s0 = child_status(0, 0);
	int s1 = child_status(1, 0);
	int s2 = child_status(2, 0);
	int s3 = child_status(3, 0);
	int s9 = child_status(9, 0);
	int sk = child_status(0, SIGKILL);

	errno = 99;
	if (check(unzip_status_ok(s0, FALSE) == 1 && unzip_status_ok(s0, TRUE) == 1,
	          "exit 0 accepted regardless of errno"))
		return 1;
	errno = 0;
	if (check(unzip_status_ok(s1, FALSE) == 0 && unzip_status_ok(s2, FALSE) == 0,
	          "exit 1 and 2 rejected when allow_error2_in_unzip is FALSE"))
		return 1;
	errno = 99;
	if (check(unzip_status_ok(s1, TRUE) == 1 && unzip_status_ok(s2, TRUE) == 1,
	          "exit 1 and 2 accepted when allow_error2_in_unzip is TRUE"))
		return 1;
	errno = 0;
	if (check(unzip_status_ok(s3, TRUE) == 0 && unzip_status_ok(s9, TRUE) == 0,
	          "exit 3 and 9 rejected even when allow_error2_in_unzip is TRUE"))
		return 1;
	return check(unzip_status_ok(-1, TRUE) == 0 && unzip_status_ok(sk, TRUE) == 0,
	             "wait failure (-1) and signal death rejected");
}

/* avinfo(): hardened against 0xffffffff chunk wraparound, zero dwScale/height,
 * and FILE* descriptor leaks on error paths. */
static int t_avihard(void)
{
	static struct VIDEO vi;
	FILE *f;
	int fd_before, fd_after, i, rc;

	/* 1. Chunk size 0xffffffff wraps size+(size&1) to 0 in uint32_t on master */
	static const unsigned char wrap_avi[] =
		"RIFF\x20\x00\x00\x00" "AVI "
		"JUNK\xff\xff\xff\xff" "12345678";
	f = fopen("wrap.avi", "wb");
	fwrite(wrap_avi, 1, sizeof(wrap_avi) - 1, f);
	fclose(f);
	alarm(3);
	rc = avinfo("wrap.avi", &vi);
	alarm(0);
	unlink("wrap.avi");
	if (check(rc == 1, "0xffffffff chunk size rejected without infinite loop"))
		return 1;

	/* 2. strh.dwScale == 0 and avih.dwHeight == 0 must not divide by zero */
	{
		unsigned char zbuf[12 + 8 + sizeof(AVIMAINHEADER) + 8 + sizeof(AVISTREAMHEADER) + 12];
		unsigned char *p = zbuf;
		AVIMAINHEADER avih;
		AVISTREAMHEADER strh;
		DWORD sz;

		memset(&avih, 0, sizeof(avih));
		avih.dwWidth = 640;
		avih.dwHeight = 0;
		memset(&strh, 0, sizeof(strh));
		strh.fccType = MKTAG('v','i','d','s');
		strh.fccHandler = MKTAG('X','V','I','D');
		strh.dwRate = 25;
		strh.dwScale = 0;

		memcpy(p, "RIFF", 4); p += 4;
		sz = (DWORD)(sizeof(zbuf) - 8);
		memcpy(p, &sz, 4); p += 4;
		memcpy(p, "AVI ", 4); p += 4;
		memcpy(p, "avih", 4); p += 4;
		sz = (DWORD)sizeof(avih);
		memcpy(p, &sz, 4); p += 4;
		memcpy(p, &avih, sizeof(avih)); p += sizeof(avih);
		memcpy(p, "strh", 4); p += 4;
		sz = (DWORD)sizeof(strh);
		memcpy(p, &sz, 4); p += 4;
		memcpy(p, &strh, sizeof(strh)); p += sizeof(strh);
		memcpy(p, "LIST\x04\x00\x00\x00" "movi", 12);

		f = fopen("zero.avi", "wb");
		fwrite(zbuf, 1, sizeof(zbuf), f);
		fclose(f);
		memset(&vi, 0, sizeof(vi));
		rc = avinfo("zero.avi", &vi);
		unlink("zero.avi");
		if (check(rc == 0 && vi.width == 640 && vi.height == 0 && vi.fps == 0.0,
		          "zero dwScale and height yield finite 0.0 fps without divide-by-zero"))
			return 1;
	}

	/* 3. Repeated error paths must not leak FILE* descriptors */
	f = fopen("notavi.avi", "wb");
	fwrite("NOT_A_RIFF_FILE!", 1, 16, f);
	fclose(f);
	fd_before = open("/dev/null", O_RDONLY);
	if (fd_before >= 0) close(fd_before);
	for (i = 0; i < 32; i++)
		(void)avinfo("notavi.avi", &vi);
	fd_after = open("/dev/null", O_RDONLY);
	if (fd_after >= 0) close(fd_after);
	unlink("notavi.avi");
	return check(fd_before >= 0 && fd_after == fd_before, "avinfo() error paths do not leak descriptors");
}

static size_t put_be16(unsigned char *p, unsigned int v) {
	p[0] = (unsigned char)((v >> 8) & 0xff); p[1] = (unsigned char)(v & 0xff); return 2;
}
static size_t put_be32(unsigned char *p, unsigned int v) {
	p[0] = (unsigned char)((v >> 24) & 0xff); p[1] = (unsigned char)((v >> 16) & 0xff);
	p[2] = (unsigned char)((v >> 8) & 0xff);  p[3] = (unsigned char)(v & 0xff); return 4;
}
static size_t mk_box(unsigned char *dst, const char tag[4], const unsigned char *pay, size_t plen) {
	put_be32(dst, (unsigned int)(8 + plen));
	memcpy(dst + 4, tag, 4);
	if (plen) memcpy(dst + 8, pay, plen);
	return 8 + plen;
}

/* avinfo(): MKV (EBML) and MP4 (ISO BMFF) valid headers + malformed/corrupt inputs + fd leak check */
static int t_mkvmp4(void)
{
	static struct VIDEO vi;
	int ok = 1, rc, fd_before, fd_after;
	FILE *fp;

	/* 1. Valid MKV: 1920x1080 HEVC 23.976fps + 48000Hz 6ch E-AC-3 */
	static const unsigned char mkv_valid[] = {
		/* EBML header (id 1A45DFA3, size 5) */
		0x1A,0x45,0xDF,0xA3, 0x85, 0x42,0x86,0x81,0x01,0x00,
		/* Segment (id 18538067, unknown size 0xFF) */
		0x18,0x53,0x80,0x67, 0xFF,
		/* Tracks (id 1654AE6B, size 0x5B = 91 -> 0xDB) */
		0x16,0x54,0xAE,0x6B, 0xDB,
		/* TrackEntry #1: video (id AE, size 52 = 0x34 -> 0xB4) */
		0xAE, 0xB4,
		  0x83, 0x81, 0x01,                                     /* TrackType = 1 (video) (3B) */
		  0x86, 0x90, 'V','_','M','P','E','G','H','/','I','S','O','/','H','E','V','C', /* CodecID (18B) */
		  0x23,0xE3,0x83, 0x84, 0x02,0x7D,0x3E,0x4D,            /* DefaultDuration = 41708365 ns (~23.976fps) (8B) */
		  0xE0, 0x88,                                           /* Video (10B) */
		    0xB0, 0x82, 0x07,0x80,                              /* PixelWidth = 1920 */
		    0xBA, 0x82, 0x04,0x38,                              /* PixelHeight = 1080 */
		  0xEC, 0x8B, 0,0,0,0,0,0,0,0,0,0,0,                    /* Void 11B -> total 3+18+8+10+13 = 52B */
		/* TrackEntry #2: audio (id AE, size 35 = 0x23 -> 0xA3) */
		0xAE, 0xA3,
		  0x83, 0x81, 0x02,                                     /* TrackType = 2 (audio) (3B) */
		  0x86, 0x86, 'A','_','E','A','C','3',                  /* CodecID = A_EAC3 (8B) */
		  0xE1, 0x89,                                           /* Audio (11B) */
		    0xB5, 0x84, 0x47,0x3B,0x80,0x00,                    /* SamplingFrequency = 48000.0f */
		    0x9F, 0x81, 0x06,                                   /* Channels = 6 */
		  0xEC, 0x8B, 0,0,0,0,0,0,0,0,0,0,0,                    /* Void 11B -> total 3+8+11+13 = 35B */
		/* Cluster (stop marker) */
		0x1F,0x43,0xB6,0x75, 0x80
	};
	fp = fopen("test.mkv", "wb");
	fwrite(mkv_valid, 1, sizeof(mkv_valid), fp);
	fclose(fp);
	memset(&vi, 0, sizeof(vi));
	rc = avinfo("test.mkv", &vi);
	unlink("test.mkv");
	if (rc != 0 || vi.width != 1920 || vi.height != 1080 ||
	    vi.fps < 23.9 || vi.fps > 24.0 ||
	    strcmp(vi.fourcc, "HEVC") != 0 || strcmp(vi.vids, "H.265/HEVC") != 0 ||
	    vi.hz != 48000 || vi.ch != 6 || strcmp(vi.audiotype, "EAC3") != 0)
		ok = 0;

	/* 2. Valid MP4 with moov AFTER mdat: 3840x2160 H264 25fps + 48000Hz 2ch AAC */
	{
		unsigned char ftyp_p[8] = {'i','s','o','m', 0,0,2,0};
		unsigned char mdat_p[16];
		unsigned char v_mdhd[24], v_hdlr[12], v_stsd[48], v_stts[16];
		unsigned char a_mdhd[24], a_hdlr[12], a_stsd[48];
		unsigned char v_stbl[160], v_minf[180], v_mdia[260], v_trak[280];
		unsigned char a_stbl[100], a_minf[120], a_mdia[200], a_trak[220];
		unsigned char moov_p[540], mp4[700];
		size_t n, m, p = 0;

		memset(mdat_p, 0, sizeof(mdat_p));
		/* video track */
		memset(v_mdhd, 0, sizeof(v_mdhd)); put_be32(v_mdhd + 12, 25000); /* timescale 25000 */
		memset(v_hdlr, 0, sizeof(v_hdlr)); memcpy(v_hdlr + 8, "vide", 4);
		memset(v_stsd, 0, sizeof(v_stsd));
		put_be32(v_stsd + 4, 1); /* entry_count */
		put_be32(v_stsd + 8, 40); memcpy(v_stsd + 12, "avc1", 4);
		put_be16(v_stsd + 8 + 32, 3840); put_be16(v_stsd + 8 + 34, 2160);
		memset(v_stts, 0, sizeof(v_stts));
		put_be32(v_stts + 4, 1); put_be32(v_stts + 8, 100); put_be32(v_stts + 12, 1000); /* 25fps */
		n = 0;
		n += mk_box(v_stbl + n, "stsd", v_stsd, sizeof(v_stsd));
		n += mk_box(v_stbl + n, "stts", v_stts, sizeof(v_stts));
		n = mk_box(v_minf, "stbl", v_stbl, n);
		m = 0;
		m += mk_box(v_mdia + m, "mdhd", v_mdhd, sizeof(v_mdhd));
		m += mk_box(v_mdia + m, "hdlr", v_hdlr, sizeof(v_hdlr));
		m += mk_box(v_mdia + m, "minf", v_minf, n);
		n = mk_box(v_trak, "mdia", v_mdia, m);

		/* audio track */
		memset(a_mdhd, 0, sizeof(a_mdhd)); put_be32(a_mdhd + 12, 48000);
		memset(a_hdlr, 0, sizeof(a_hdlr)); memcpy(a_hdlr + 8, "soun", 4);
		memset(a_stsd, 0, sizeof(a_stsd));
		put_be32(a_stsd + 4, 1);
		put_be32(a_stsd + 8, 40); memcpy(a_stsd + 12, "mp4a", 4);
		put_be16(a_stsd + 8 + 24, 2);           /* 2ch */
		put_be32(a_stsd + 8 + 32, 48000U << 16); /* 48000 Hz 16.16 */
		m = mk_box(a_stbl, "stsd", a_stsd, sizeof(a_stsd));
		m = mk_box(a_minf, "stbl", a_stbl, m);
		{
			size_t am = 0;
			am += mk_box(a_mdia + am, "mdhd", a_mdhd, sizeof(a_mdhd));
			am += mk_box(a_mdia + am, "hdlr", a_hdlr, sizeof(a_hdlr));
			am += mk_box(a_mdia + am, "minf", a_minf, m);
			m = mk_box(a_trak, "mdia", a_mdia, am);
		}
		{
			size_t mp = 0;
			mp += mk_box(moov_p + mp, "trak", v_trak, n);
			mp += mk_box(moov_p + mp, "trak", a_trak, m);
			p += mk_box(mp4 + p, "ftyp", ftyp_p, sizeof(ftyp_p));
			p += mk_box(mp4 + p, "mdat", mdat_p, sizeof(mdat_p));
			p += mk_box(mp4 + p, "moov", moov_p, mp);
		}
		fp = fopen("test.mp4", "wb");
		fwrite(mp4, 1, p, fp);
		fclose(fp);
		memset(&vi, 0, sizeof(vi));
		rc = avinfo("test.mp4", &vi);
		unlink("test.mp4");
		if (rc != 0 || vi.width != 3840 || vi.height != 2160 ||
		    vi.fps < 24.9 || vi.fps > 25.1 ||
		    strcmp(vi.fourcc, "H264") != 0 || strcmp(vi.vids, "H.264/AVC") != 0 ||
		    vi.hz != 48000 || vi.ch != 2 || strcmp(vi.audiotype, "AAC") != 0)
			ok = 0;
	}

	/* 3. Malformed/truncated MKV & MP4 must fail cleanly without leaks or crashes */
	fd_before = dup(0);
	if (fd_before >= 0) close(fd_before);
	{
		static const unsigned char bad_mkv[] = {
			0x1A,0x45,0xDF,0xA3, 0x01,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
			0x18,0x53,0x80,0x67, 0xFF, 0x16,0x54,0xAE,0x6B, 0xFF, 0xAE, 0xFF
		};
		static const unsigned char bad_mp4[] = {
			0x00,0x00,0x00,0x01, 'f','t','y','p', 0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF
		};
		fp = fopen("bad.mkv", "wb"); fwrite(bad_mkv, 1, sizeof(bad_mkv), fp); fclose(fp);
		if (avinfo("bad.mkv", &vi) == 0) ok = 0;
		unlink("bad.mkv");
		fp = fopen("bad.mp4", "wb"); fwrite(bad_mp4, 1, sizeof(bad_mp4), fp); fclose(fp);
		if (avinfo("bad.mp4", &vi) == 0) ok = 0;
		unlink("bad.mp4");
	}
	fd_after = dup(0);
	if (fd_after >= 0) close(fd_after);
	if (fd_before < 0 || fd_after != fd_before)
		ok = 0;

	return check(ok, "avinfo() parses MKV/MP4 video+audio metadata and rejects corrupt inputs without leaks");
}

/* get_audio_header_start() / get_mpeg_audio_info(): short ID3v2, invalid synchsafe,
 * truncated Xing frame must not read uninitialized stack bytes or leak fds. */
static int t_mp3hard(void)
{
	struct audio a;
	FILE *f;
	int fd, off, fd_before, fd_after;
	static const unsigned char bad_sync[10] = { 'I', 'D', '3', 4, 0, 0, 0xff, 0xff, 0xff, 0xff };
	static const unsigned char short_xing[20] = {
		0xff, 0xfb, 0x90, 0x00, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		'X', 'i', 'n', 'g', 0, 0, 0
	};

	/* 1. 3-byte "ID3" must return 0, not parse uninitialized bytes 6..9 */
	f = fopen("short_id3.mp3", "wb");
	fwrite("ID3", 1, 3, f);
	fclose(f);
	dirty_stack();
	fd = open("short_id3.mp3", O_RDONLY);
	off = get_audio_header_start(fd);
	close(fd);
	unlink("short_id3.mp3");
	if (check(off == 0, "short 3-byte ID3 returns offset 0"))
		return 1;

	/* 2. Non-synchsafe ID3v2 size bytes (MSB set) must not overflow signed shift */
	f = fopen("badsync.mp3", "wb");
	fwrite(bad_sync, 1, sizeof(bad_sync), f);
	fclose(f);
	fd = open("badsync.mp3", O_RDONLY);
	off = get_audio_header_start(fd);
	close(fd);
	unlink("badsync.mp3");
	if (check(off == 0, "non-synchsafe ID3v2 size rejected as 0"))
		return 1;

	/* 3. Truncated Xing MP3 must initialize cleanly and not leak fds */
	f = fopen("trunc_xing.mp3", "wb");
	fwrite(short_xing, 1, sizeof(short_xing), f);
	fclose(f);
	fd_before = open("/dev/null", O_RDONLY);
	if (fd_before >= 0) close(fd_before);
	dirty_stack();
	memset(&a, 0, sizeof(a));
	get_audio_info("trunc_xing.mp3", &a);
	fd_after = open("/dev/null", O_RDONLY);
	if (fd_after >= 0) close(fd_after);
	unlink("trunc_xing.mp3");
	return check(fd_before >= 0 && fd_after == fd_before &&
	             a.is_vbr == 1 && !strcmp(a.vbr_version_string, "Not LAME") &&
	             !strcmp(a.vbr_stereo_mode, "Undefined") &&
	             a.vbr_quality == 0 && a.vbr_minimum_bitrate == 0,
	             "truncated Xing MP3 leaves VBR fields deterministic with no fd leak");
}

/* create_indexfile(): must not allocate stack VLAs sized by raceI->total.files
 * or overflow when racedata holds more F_CHECKED records than total.files. */
static int t_indexfile(void)
{
	struct VARS v;
	RACEDATA rd;
	FILE *fp;
	char buf[1024];
	size_t n;
	int i;
	static const char *const names[] = {
		"10_ten.mp3", "02_Two.mp3", "09_nine.mp3", "01_one.mp3",
		"08_eight.mp3", "03_three.mp3", "07_seven.mp3", "04_four.mp3",
		"06_six.mp3", "05_five.mp3"
	};
	static const char expected[] =
		"01_one.mp3\n02_Two.mp3\n03_three.mp3\n04_four.mp3\n05_five.mp3\n"
		"06_six.mp3\n07_seven.mp3\n08_eight.mp3\n09_nine.mp3\n10_ten.mp3\n";

	/* 1. More F_CHECKED records than raceI->total.files (stack overflow on master) */
	fp = fopen("idx_race", "wb");
	for (i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++) {
		memset(&rd, 0, sizeof(rd));
		rd.status = F_CHECKED;
		strlcpy(rd.fname, names[i], sizeof(rd.fname));
		fwrite(&rd, sizeof(rd), 1, fp);
	}
	memset(&rd, 0, sizeof(rd));
	rd.status = F_BAD;
	strlcpy(rd.fname, "00_bad.mp3", sizeof(rd.fname));
	fwrite(&rd, sizeof(rd), 1, fp);
	fclose(fp);

	memset(&v, 0, sizeof(v));
	v.total.files = 2;
	create_indexfile("idx_race", &v, "idx.m3u");
	fp = fopen("idx.m3u", "rb");
	n = fp ? fread(buf, 1, sizeof(buf) - 1, fp) : 0;
	if (fp) fclose(fp);
	buf[n] = '\0';
	unlink("idx_race");
	unlink("idx.m3u");
	if (check(strcmp(buf, expected) == 0,
	          "create_indexfile() handles more records than total.files and sorts F_CHECKED entries"))
		return 1;

	/* 2. Empty racedata with total.files == 0 (zero-length VLA UB on master) */
	fp = fopen("idx_empty", "wb");
	fclose(fp);
	memset(&v, 0, sizeof(v));
	v.total.files = 0;
	create_indexfile("idx_empty", &v, "idx_empty.m3u");
	fp = fopen("idx_empty.m3u", "rb");
	n = fp ? fread(buf, 1, sizeof(buf), fp) : 1;
	if (fp) fclose(fp);
	unlink("idx_empty");
	unlink("idx_empty.m3u");
	return check(n == 0, "create_indexfile() handles empty racedata with total.files == 0");
}

/* verify_racedata()/remove_from_race()/writerace()/readrace(): clean verify and
 * absent remove must not rewrite racedata; missing files, trailing short records,
 * and multi-chunk (>64) overwrites must work cleanly. */
static int t_racedataio(void)
{
	struct VARS v;
	struct USERINFO *ui[ng_max_racers];
	struct GROUPINFO *gi[ng_max_racers];
	struct timeval tv[2];
	struct stat st;
	FILE *fp;
	char name[32];
	int i, ok = 1;

	memset(ui, 0, sizeof(ui));
	memset(gi, 0, sizeof(gi));

	/* 1. Write 150 entries (>2 chunks of 64) and overwrite entry #70 in place */
	unlink("rd_io");
	for (i = 0; i < 150; i++) {
		snprintf(name, sizeof(name), "rd_%03d.r00", i);
		put(name, "x");
		memset(&v, 0, sizeof(v));
		strlcpy(v.file.name, name, sizeof(v.file.name));
		strlcpy(v.user.name, "racer1", sizeof(v.user.name));
		strlcpy(v.user.group, "grp1", sizeof(v.user.group));
		v.file.size = 1000;
		v.file.speed = 500;
		writerace("rd_io", &v, (unsigned int)(i + 1), F_CHECKED);
	}
	/* Overwrite entry #70 with a different size */
	memset(&v, 0, sizeof(v));
	strlcpy(v.file.name, "rd_070.r00", sizeof(v.file.name));
	strlcpy(v.user.name, "racer1", sizeof(v.user.name));
	strlcpy(v.user.group, "grp1", sizeof(v.user.group));
	v.file.size = 2000;
	v.file.speed = 500;
	writerace("rd_io", &v, 0xdeadbeefU, F_CHECKED);

	if (stat("rd_io", &st) != 0 || (size_t)st.st_size != 150 * sizeof(RACEDATA))
		ok = 0;
	memset(&v, 0, sizeof(v));
	readrace("rd_io", &v, ui, gi);
	if (v.total.users != 1 || !ui[0] || ui[0]->files != 150 || v.total.size != 151000)
		ok = 0;
	for (i = 0; i < ng_max_racers; i++) {
		ng_free(ui[i]);
		ng_free(gi[i]);
	}
	if (check(ok, "writerace()/readrace() handle multi-chunk writes and in-place overwrite"))
		goto cleanup;

	/* 2. Clean verify_racedata() and absent remove_from_race() must NOT rewrite rd_io */
	tv[0].tv_sec = tv[1].tv_sec = 1000000;
	tv[0].tv_usec = tv[1].tv_usec = 0;
	if (utimes("rd_io", tv) != 0)
		ok = 0;
	memset(&v, 0, sizeof(v));
	if (verify_racedata("rd_io", &v) != 1 || stat("rd_io", &st) != 0 || st.st_mtime != 1000000)
		ok = 0;
	if (check(ok, "clean verify_racedata() skips rewriting racedata"))
		goto cleanup;

	remove_from_race("rd_io", "does_not_exist.r00", &v);
	if (stat("rd_io", &st) != 0 || st.st_mtime != 1000000)
		ok = 0;
	if (check(ok, "absent remove_from_race() skips rewriting racedata"))
		goto cleanup;

	/* 3. Missing file + trailing short record are pruned and -missing marker created */
	unlink("rd_070.r00");
	fp = fopen("rd_io", "ab");
	fwrite("short", 1, 5, fp);
	fclose(fp);
	if (verify_racedata("rd_io", &v) != 1 ||
	    stat("rd_io", &st) != 0 || (size_t)st.st_size != 149 * sizeof(RACEDATA) ||
	    !fileexists("rd_070.r00-missing"))
		ok = 0;
	unlink("rd_070.r00-missing");
	if (check(ok, "dirty verify_racedata() prunes missing file and trailing short bytes"))
		goto cleanup;

	/* 4. Present remove_from_race() drops exactly that entry */
	remove_from_race("rd_io", "rd_005.r00", &v);
	if (stat("rd_io", &st) != 0 || (size_t)st.st_size != 148 * sizeof(RACEDATA))
		ok = 0;
	check(ok, "remove_from_race() removes matching entry cleanly");

cleanup:
	unlink("rd_io");
	for (i = 0; i < 150; i++) {
		snprintf(name, sizeof(name), "rd_%03d.r00", i);
		unlink(name);
	}
	return ok ? 0 : 1;
}

/* readsfv(..., 1), delete_sfv(), and testfiles(): linear lookup equivalence,
 * case-insensitive -missing unlink, and testfiles() compaction when a racedata
 * entry is missing from disk. */
static int t_sfvlookup(void)
{
	struct VARS v;
	struct LOCATIONS loc;
	SFVDATA sd;
	RACEDATA rd;
	FILE *fp;
	unsigned int crc;
	int ok = 1;

	/* 1. readsfv(..., 1) with lenient dir matching */
	fp = fopen("lk_sfv", "wb");
	memset(&sd, 0, sizeof(sd));
	sd.crc32 = 0x11111111U;
	strlcpy(sd.fname, "some.file.r00", sizeof(sd.fname));
	fwrite(&sd, sizeof(sd), 1, fp);
	memset(&sd, 0, sizeof(sd));
	sd.crc32 = 0x22222222U;
	strlcpy(sd.fname, "other.r01", sizeof(sd.fname));
	fwrite(&sd, sizeof(sd), 1, fp);
	memset(&sd, 0, sizeof(sd));
	sd.crc32 = 0x33333333U;
	strlcpy(sd.fname, "third.r02", sizeof(sd.fname));
	fwrite(&sd, sizeof(sd), 1, fp);
	fclose(fp);

	put("Some_File.r00", "a");
	put("OTHER.R01", "b");
	memset(&v, 0, sizeof(v));
	strlcpy(v.file.name, "some_file.r00", sizeof(v.file.name));
	crc = readsfv("lk_sfv", &v, 1);
	if (crc != 0x11111111U || v.total.files != 3 || v.total.files_missing != 1)
		ok = 0;
	unlink("Some_File.r00");
	unlink("OTHER.R01");
	if (check(ok, "readsfv(..., 1) matches CRC and counts present files leniently"))
		goto cleanup;

	/* 2. delete_sfv() unlinks case-mismatched -missing markers without touching unrelated ones */
	put("Some.File.r00-missing", "");
	put("unrelated.r99-missing", "");
	memset(&v, 0, sizeof(v));
	delete_sfv("lk_sfv", &v);
	if (fileexists("Some.File.r00-missing") || !fileexists("unrelated.r99-missing"))
		ok = 0;
	unlink("Some.File.r00-missing");
	unlink("unrelated.r99-missing");
	if (check(ok, "delete_sfv() unlinks case-mismatched -missing marker and keeps unrelated ones"))
		goto cleanup;

	/* 3. testfiles() compacts missing entries and updates remaining F_NOTCHECKED entries */
	fp = fopen("lk_race", "wb");
	memset(&rd, 0, sizeof(rd));
	rd.crc32 = 0x11111111U;
	rd.status = F_NOTCHECKED;
	strlcpy(rd.fname, "some.file.r00", sizeof(rd.fname));
	fwrite(&rd, sizeof(rd), 1, fp);
	memset(&rd, 0, sizeof(rd));
	rd.crc32 = 0x22222222U;
	rd.status = F_NOTCHECKED;
	strlcpy(rd.fname, "other.r01", sizeof(rd.fname));
	fwrite(&rd, sizeof(rd), 1, fp);
	fclose(fp);

	put("other.r01", "data");
	memset(&v, 0, sizeof(v));
	memset(&loc, 0, sizeof(loc));
	loc.sfv = "lk_sfv";
	loc.race = "lk_race";
	strlcpy(loc.path, "/site/test/Rel-GRP", sizeof(loc.path));
	testfiles(&loc, &v, 0);

	fp = fopen("lk_race", "rb");
	if (!fp || fread(&rd, sizeof(rd), 1, fp) != 1 || fread(&sd, 1, 1, fp) != 0 ||
	    strcmp(rd.fname, "other.r01") != 0 || rd.status != F_CHECKED ||
	    !fileexists("some.file.r00-missing"))
		ok = 0;
	if (fp) fclose(fp);
	unlink("other.r01");
	unlink("some.file.r00-missing");
	check(ok, "testfiles() drops missing record and persists F_CHECKED for subsequent entries");

cleanup:
	unlink("lk_sfv");
	unlink("lk_race");
	return ok ? 0 : 1;
}

/* convert()/convert_user()/convert_group(): dynamic size cookie %! (B/KB/MB/GB/TB) */
static int t_convhsize(void)
{
	static struct VARS v;
	static struct USERINFO u, *ui[1];
	static struct GROUPINFO g, *gi[1];
	int ok = 1;

	memset(&v, 0, sizeof(v));
	memset(&u, 0, sizeof(u));
	memset(&g, 0, sizeof(g));
	ui[0] = &u;
	gi[0] = &g;
	strlcpy(u.name, "alice", sizeof(u.name));
	strlcpy(g.name, "GRP", sizeof(g.name));

	v.total.size = 0;
	ok &= !strcmp(convert(&v, ui, gi, "%!"), "0.00 B");
	v.total.size = 512;
	ok &= !strcmp(convert(&v, ui, gi, "%!"), "512.00 B");
	v.total.size = 4096;
	ok &= !strcmp(convert(&v, ui, gi, "%.0!"), "4 KB");
	v.total.size = (off_t)700 * 1024 * 1024;
	ok &= !strcmp(convert(&v, ui, gi, "%.1!"), "700.0 MB");
	v.total.size = (off_t)50 * 1024 * 1024 * 1024;
	ok &= !strcmp(convert(&v, ui, gi, "%.1!"), "50.0 GB");
	ok &= !strcmp(convert(&v, ui, gi, "%10.1!"), "   50.0 GB");
	ok &= !strcmp(convert(&v, ui, gi, "%-10.1!"), "50.0 GB   ");
	ok &= !strcmp(convert(&v, ui, gi, "%.0m"), "51200");
	v.total.size = (off_t)1536 * 1024 * 1024 * 1024;
	ok &= !strcmp(convert(&v, ui, gi, "%!"), "1.50 TB");
	ok &= (strlen(convert(&v, ui, gi, "%.99!")) < 32);

	u.bytes = (unsigned long long)1610612736ULL;
	g.bytes = (unsigned long long)53687091200ULL;
	ok &= !strcmp(convert_user(&v, &u, gi, "%.2!", 0), "1.50 GB");
	ok &= !strcmp(convert_group(&v, &g, "%9.1!", 0), "  50.0 GB");
	return check(ok, "convert()/convert_user()/convert_group() %! scales B/KB/MB/GB/TB with width/precision");
}

int main(int argc, char **argv)
{
	const char *t = argc > 1 ? argv[1] : "";

	if (!strcmp(t, "racers")) return t_racers();
	if (!strcmp(t, "sfv4g")) return t_sfv4g();
	if (!strcmp(t, "diz")) return t_diz();
	if (!strcmp(t, "bitrate")) return t_bitrate();
	if (!strcmp(t, "markbad")) return t_markbad();
	if (!strcmp(t, "getstats")) return t_getstats(argc > 2 ? argv[2] : ".");
	if (!strcmp(t, "sfvdata")) return t_sfvdata();
	if (!strcmp(t, "missing")) return t_missing();
	if (!strcmp(t, "matchpath")) return t_matchpath();
	if (!strcmp(t, "writetop")) return t_writetop();
	if (!strcmp(t, "dirlist")) return t_dirlist();
	if (!strcmp(t, "extsub")) return t_extsub();
	if (!strcmp(t, "avi")) return t_avi();
	if (!strcmp(t, "avihard")) return t_avihard();
	if (!strcmp(t, "mkvmp4")) return t_mkvmp4();
	if (!strcmp(t, "mp3hard")) return t_mp3hard();
	if (!strcmp(t, "indexfile")) return t_indexfile();
	if (!strcmp(t, "racedataio")) return t_racedataio();
	if (!strcmp(t, "sfvlookup")) return t_sfvlookup();
	if (!strcmp(t, "lenient")) return t_lenient();
	if (!strcmp(t, "unpad")) return t_unpad();
	if (!strcmp(t, "convrange")) return t_convrange();
	if (!strcmp(t, "banned")) return t_banned();
	if (!strcmp(t, "dirname")) return t_dirname();
	if (!strcmp(t, "mirror")) return t_mirror();
	if (!strcmp(t, "convpct")) return t_convpct();
	if (!strcmp(t, "convbytes")) return t_convbytes();
	if (!strcmp(t, "convhsize")) return t_convhsize();
	if (!strcmp(t, "unzipok")) return t_unzipok();
	fprintf(stderr, "unknown test %s\n", t);
	return 2;
}
