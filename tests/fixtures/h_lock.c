/* Regression harness for release locking (create_lock / update_lock / remove_lock).
 * Verifies:
 *   1. A contended create_lock() returns PROGTYPE_ZIPSCRIPT without stalling 1s or
 *      breaking the active holder's lock, an unowned remove_lock() is a no-op,
 *      a fresh process can acquire after a contended waiter exits and the holder unlocks,
 *      dead-PID recovery works, and cooperative update_lock(0, 0) signaling works.
 *   2. 6 concurrent workers taking the lock never overlap in the critical section.
 * Prints RESULT:PASS or RESULT:FAIL. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include "zsfunctions.h"
#include "race-file.h"
#include "objects.h"

static int check(int cond, const char *what)
{
	printf("RESULT:%s %s\n", cond ? "PASS" : "FAIL", what);
	return cond ? 0 : 1;
}

static long elapsed_ms(const struct timeval *a, const struct timeval *b)
{
	return (b->tv_sec - a->tv_sec) * 1000L + (b->tv_usec - a->tv_usec) / 1000L;
}

static int acquire_loop(struct VARS *v, const char *rel)
{
	int m, tries;

	memset(v, 0, sizeof(*v));
	m = create_lock(v, rel, PROGTYPE_ZIPSCRIPT, 3, 0);
	if (m == 0)
		return 0;
	for (tries = 0; tries < 200; tries++) {
		usleep(20000);
		m = create_lock(v, rel, PROGTYPE_ZIPSCRIPT, 0, v->data_queue);
		if (m == 0)
			return 0;
	}
	return -1;
}

static int t_contended(const char *rel)
{
	struct VARS va;
	pid_t pid;
	int status = 0;

	memset(&va, 0, sizeof(va));
	maketempdir((char *)rel);
	if (create_lock(&va, rel, PROGTYPE_ZIPSCRIPT, 3, 0) != 0)
		return check(0, "holder acquires initial lock");

	pid = fork();
	if (pid == 0) {
		struct VARS vb;
		struct timeval t0, t1;
		int r;

		memset(&vb, 0, sizeof(vb));
		gettimeofday(&t0, NULL);
		r = create_lock(&vb, rel, PROGTYPE_ZIPSCRIPT, 3, 0);
		gettimeofday(&t1, NULL);
		/* Calling remove_lock() without owning the lock must not clear va's lock. */
		remove_lock(&vb);
		if (r != PROGTYPE_ZIPSCRIPT)
			_exit(10);
		if (elapsed_ms(&t0, &t1) >= 800)
			_exit(11);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0) {
		remove_lock(&va);
		return check(0, "waitpid for contended child");
	}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		remove_lock(&va);
		return check(0, "contended create_lock returned active progtype promptly without stalling");
	}
	/* Verify holder still owns the lock (unowned remove_lock in child didn't clear it). */
	if (update_lock(&va, 1, 0) <= 0) {
		remove_lock(&va);
		return check(0, "holder still owns lock after contended child");
	}
	remove_lock(&va);

	/* Fresh process must acquire cleanly after a contended waiter exited without claiming. */
	pid = fork();
	if (pid == 0) {
		struct VARS vc;

		memset(&vc, 0, sizeof(vc));
		if (create_lock(&vc, rel, PROGTYPE_ZIPSCRIPT, 3, 0) != 0)
			_exit(12);
		if (update_lock(&vc, 1, 0) <= 0) {
			remove_lock(&vc);
			_exit(13);
		}
		remove_lock(&vc);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
		return check(0, "fresh process acquired lock after contended waiter exited and holder unlocked");

	/* Dead holder recovery: child acquires lock and exits without calling remove_lock(). */
	pid = fork();
	if (pid == 0) {
		struct VARS vd;

		memset(&vd, 0, sizeof(vd));
		if (create_lock(&vd, rel, PROGTYPE_ZIPSCRIPT, 3, 0) != 0)
			_exit(14);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
		return check(0, "dead-holder child acquired lock");
	memset(&va, 0, sizeof(va));
	if (create_lock(&va, rel, PROGTYPE_RESCAN, 3, 0) != 0)
		return check(0, "lock recovered after holder exited without unlocking");

	/* Cooperative yield: contended waiter signals via update_lock(0, 0), holder sees 0. */
	pid = fork();
	if (pid == 0) {
		struct VARS vb;

		memset(&vb, 0, sizeof(vb));
		if (create_lock(&vb, rel, PROGTYPE_ZIPSCRIPT, 3, 0) != PROGTYPE_RESCAN)
			_exit(15);
		update_lock(&vb, 0, 0);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		remove_lock(&va);
		return check(0, "contended waiter signaled rescan yield");
	}
	if (update_lock(&va, 1, 0) != 0) {
		remove_lock(&va);
		return check(0, "holder observed cooperative yield from update_lock(0, 0)");
	}
	remove_lock(&va);
	return check(1, "contended lock, unowned remove_lock, post-waiter acquire, dead-PID recovery, and yield");
}

static int t_mutex(const char *rel, const char *marker)
{
	pid_t pids[6];
	int i, status, failed = 0;

	maketempdir((char *)rel);
	unlink(marker);

	for (i = 0; i < 6; i++) {
		pids[i] = fork();
		if (pids[i] == 0) {
			struct VARS v;
			int fd;

			if (acquire_loop(&v, rel) != 0)
				_exit(20);
			fd = open(marker, O_CREAT | O_EXCL | O_WRONLY, 0600);
			if (fd == -1) {
				remove_lock(&v);
				_exit(21); /* overlap detected */
			}
			close(fd);
			usleep(30000);
			if (update_lock(&v, 1, 0) <= 0) {
				unlink(marker);
				remove_lock(&v);
				_exit(22);
			}
			if (unlink(marker) != 0) {
				remove_lock(&v);
				_exit(23);
			}
			remove_lock(&v);
			_exit(0);
		}
		if (pids[i] < 0)
			failed = 1;
	}
	for (i = 0; i < 6; i++) {
		if (pids[i] > 0) {
			if (waitpid(pids[i], &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
				failed = 1;
		}
	}
	unlink(marker);
	return check(!failed, "6 concurrent workers kept mutual exclusion in critical section");
}

static int t_throttle(const char *rel)
{
	pid_t pid;
	int status = 0;

	maketempdir((char *)rel);

	pid = fork();
	if (pid == 0) {
		struct VARS va;
		char bak[PATH_MAX + 8];
		int i;
		pid_t cpid;
		int cstatus = 0;

		memset(&va, 0, sizeof(va));
		if (create_lock(&va, rel, PROGTYPE_RESCAN, 3, 0) != 0)
			_exit(30);
		/* First update_lock() after create_lock() must hit headdata and prime throttle. */
		if (update_lock(&va, 1, 0) <= 1) {
			remove_lock(&va);
			_exit(31);
		}
		/* Temporarily move headdata aside: throttled calls within 100ms must not open() it. */
		snprintf(bak, sizeof(bak), "%s.bak", va.headpath);
		if (rename(va.headpath, bak) != 0) {
			remove_lock(&va);
			_exit(32);
		}
		for (i = 0; i < 10; i++) {
			if (update_lock(&va, 1, 0) <= 0) {
				rename(bak, va.headpath);
				remove_lock(&va);
				_exit(33);
			}
		}
		if (rename(bak, va.headpath) != 0)
			_exit(34);

		/* datatype != 0 must bypass throttle and persist immediately. */
		if (update_lock(&va, 1, 2) <= 0 || read_headdata(va.headpath) != 2 ||
		    va.data_type != 2 || va.misc.release_type != 2) {
			remove_lock(&va);
			_exit(35);
		}
		/* Throttled call must still preserve cached release_type/data_type. */
		va.misc.release_type = 0;
		if (update_lock(&va, 1, 0) <= 0 || va.misc.release_type != 2 || va.data_type != 2) {
			remove_lock(&va);
			_exit(39);
		}

		/* Cooperative yield must still be observed promptly after the 100ms window. */
		cpid = fork();
		if (cpid == 0) {
			struct VARS vb;

			memset(&vb, 0, sizeof(vb));
			if (create_lock(&vb, rel, PROGTYPE_ZIPSCRIPT, 3, 0) != PROGTYPE_RESCAN)
				_exit(36);
			update_lock(&vb, 0, 0);
			_exit(0);
		}
		if (cpid < 0 || waitpid(cpid, &cstatus, 0) < 0 ||
		    !WIFEXITED(cstatus) || WEXITSTATUS(cstatus) != 0) {
			remove_lock(&va);
			_exit(37);
		}
		usleep(150000);
		if (update_lock(&va, 1, 0) != 0) {
			remove_lock(&va);
			_exit(38);
		}
		remove_lock(&va);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
		return check(0, "update_lock() throttles tight loops while preserving datatype writes and yield");
	return check(1, "update_lock() throttles tight loops while preserving datatype writes and yield");
}

static int t_targeted(const char *rel)
{
	struct VARS va;
	pid_t pid;
	int status = 0;

	maketempdir((char *)rel);

	/* 1. Stale update_lock(0, 0) and force_lock=2 must not disturb a live upload lock. */
	memset(&va, 0, sizeof(va));
	if (create_lock(&va, rel, PROGTYPE_ZIPSCRIPT, 3, 0) != 0)
		return check(0, "upload acquires lock");
	pid = fork();
	if (pid == 0) {
		struct VARS vb;

		memset(&vb, 0, sizeof(vb));
		if (create_lock(&vb, rel, PROGTYPE_ZIPSCRIPT, 3, 0) != PROGTYPE_ZIPSCRIPT)
			_exit(40);
		update_lock(&vb, 0, 0);
		if (create_lock(&vb, rel, PROGTYPE_ZIPSCRIPT, 2, 0) != PROGTYPE_ZIPSCRIPT)
			_exit(41);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		remove_lock(&va);
		return check(0, "force_lock=2 refused to steal live upload lock");
	}
	if (update_lock(&va, 1, 0) <= 0) {
		remove_lock(&va);
		return check(0, "stale update_lock(0, 0) left live upload lock intact");
	}
	remove_lock(&va);

	/* 2. Stale update_lock(0, 0) and force_lock=2 must not disturb a live postdel lock. */
	memset(&va, 0, sizeof(va));
	if (create_lock(&va, rel, PROGTYPE_POSTDEL, 3, 0) != 0)
		return check(0, "postdel acquires lock");
	pid = fork();
	if (pid == 0) {
		struct VARS vb;

		memset(&vb, 0, sizeof(vb));
		if (create_lock(&vb, rel, PROGTYPE_ZIPSCRIPT, 3, 0) != PROGTYPE_POSTDEL)
			_exit(42);
		update_lock(&vb, 0, 0);
		if (create_lock(&vb, rel, PROGTYPE_ZIPSCRIPT, 2, 0) != PROGTYPE_POSTDEL)
			_exit(43);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		remove_lock(&va);
		return check(0, "force_lock=2 refused to steal live postdel lock");
	}
	if (update_lock(&va, 1, 0) <= 0) {
		remove_lock(&va);
		return check(0, "stale update_lock(0, 0) left live postdel lock intact");
	}
	remove_lock(&va);

	/* 3. force_lock=2 still overrides a live PROGTYPE_RESCAN lock after timeout. */
	memset(&va, 0, sizeof(va));
	if (create_lock(&va, rel, PROGTYPE_RESCAN, 3, 0) != 0)
		return check(0, "rescan acquires lock");
	pid = fork();
	if (pid == 0) {
		struct VARS vb;

		memset(&vb, 0, sizeof(vb));
		if (create_lock(&vb, rel, PROGTYPE_ZIPSCRIPT, 2, 0) != 0)
			_exit(44);
		remove_lock(&vb);
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		remove_lock(&va);
		return check(0, "force_lock=2 still overrides live rescan lock");
	}
	remove_lock(&va);
	return check(1, "yield and force_lock target PROGTYPE_RESCAN only, leaving uploads and postdel intact");
}

int main(int argc, char **argv)
{
	const char *mode = argc > 1 ? argv[1] : "";
	const char *rel = argc > 2 ? argv[2] : "/lock-test";
	const char *marker = argc > 3 ? argv[3] : "crit.active";

	if (!strcmp(mode, "contended"))
		return t_contended(rel);
	if (!strcmp(mode, "mutex"))
		return t_mutex(rel, marker);
	if (!strcmp(mode, "throttle"))
		return t_throttle(rel);
	if (!strcmp(mode, "targeted"))
		return t_targeted(rel);
	fprintf(stderr, "usage: %s contended|mutex|throttle|targeted <relpath> [marker]\n", argv[0]);
	return 2;
}
