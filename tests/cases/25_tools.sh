#!/bin/bash
# Additional tool and end-to-end coverage: --config/--fullconfig, cleanup, audiosort,
# multi-disk ZIP completion, ng-undupe/ng-deldir record manipulation, showlog valid
# dirlog/nukelog parsing, sitewho smoke checks, and fluffer_owner xattr self-test.
. "$TESTDIR/lib.sh"

# 1. zipscript-c --config and --fullconfig
noasan "zipscript-c --config runs clean" "$BIN/zipscript-c" --config
ok "grep -q '#define ' '$WORK/_out'" "zipscript-c --config outputs configuration"
noasan "zipscript-c --fullconfig runs clean" "$BIN/zipscript-c" --fullconfig
ok "grep -q 'sfv_dirs' '$WORK/_out'" "zipscript-c --fullconfig includes defaulted options"

# 2. cleanup: removes broken symlinks while keeping live symlinks and regular files
cldir="$WORK/cleanup_test"
rm -rf "$cldir"
mkdir -p "$cldir/Live.Release-GRP"
echo keep > "$cldir/regular.txt"
ln -s "Live.Release-GRP" "$cldir/(incomplete)-Live.Release-GRP"
ln -s "$cldir/Live.Release-GRP" "$cldir/(incomplete)-LiveAbs.Release-GRP"
ln -s "Gone.Release-GRP" "$cldir/(incomplete)-Gone.Release-GRP"
noasan "cleanup removes dangling symlink in current dir" sh -c "cd '$cldir' && '$BIN/cleanup'"
ok "[ ! -L '$cldir/(incomplete)-Gone.Release-GRP' ]" "cleanup removed broken symlink"
ok "[ -L '$cldir/(incomplete)-Live.Release-GRP' ]" "cleanup preserved live symlink"
ok "[ -L '$cldir/(incomplete)-LiveAbs.Release-GRP' ]" "cleanup preserved live absolute symlink"
ok "[ -f '$cldir/regular.txt' ]" "cleanup preserved regular file"

# cleanup view mode (argument starting with '/') must not delete broken symlinks or read OOB on short symlink targets
mkdir -p "$SITE/test"
ln -sfn "Definitely.Gone-GRP" "$SITE/test/(incomplete)-Definitely.Gone-GRP"
ln -sfn "/tmp" "$SITE/test/(incomplete)-ShortTarget-GRP"
noasan "cleanup view mode runs clean" "$BIN/cleanup" /
ok "[ -L '$SITE/test/(incomplete)-Definitely.Gone-GRP' ]" "cleanup view mode kept broken symlink"
rm -f "$SITE/test/(incomplete)-Definitely.Gone-GRP" "$SITE/test/(incomplete)-ShortTarget-GRP"
rm -rf "$cldir"

# 2b. racestats: reads sfvdata (not g.l.path) and strips trailing slash on argv[1]
rsd=$(mkrel test RaceStats.Rel-GRP)
echo part1 > "$rsd/f.r01"; echo part2 > "$rsd/f.r02"
printf 'f.r01 %s\r\nf.r02 %s\r\n' "$(crc32hex "$rsd/f.r01")" "$(crc32hex "$rsd/f.r02")" > "$rsd/rel.sfv"
rm -f "$rsd/f.r02"
run_zs rel.sfv "$rsd" 0 >/dev/null 2>&1
upload "$rsd" f.r01 >/dev/null 2>&1
noasan "racestats runs clean with trailing slash" sh -c "cd / && '$BIN/racestats' '${rsd#/}/'"
ok "grep -qE '(\{RaceStats\.Rel-GRP\} \{1\} \{2\}|RaceStats\.Rel-GRP/1/2)' '$WORK/_out'" "racestats stripped trailing slash and read expected file count from sfvdata"

# 3. audiosort: stock binary smoke test + enabled sort-symlink verification
d=$(mkrel incoming/mp3 Sort_Artist-Sort_Album-2010-GRP)
python3 - "$d/01-song.mp3" <<'PY'
import sys
frame = bytes([0xFF, 0xFB, (11 << 4), 0x00]) + bytes(144000 * 192 // 44100 - 4)
tag = bytearray(128)
tag[0:3] = b"TAG"
for off, s in ((3, b"Track One"), (33, b"Sort Artist"), (63, b"Sort Album"), (93, b"2010")):
    tag[off:off + len(s)] = s
tag[127] = 17  # Rock
open(sys.argv[1], "wb").write(frame * 20 + bytes(tag))
PY
noasan "audiosort runs clean on an MP3 release" "$BIN/audiosort" "$d"

ASB="$WORK/$MODE-audiosort"
rm -rf "$ASB"
cp -a "$TREE" "$ASB"
sed -i '/define[ \t]*audio_\(genre\|year\|artist\|group\)_sort[ \t]/d' "$ASB/zipscript/conf/zsconfig.h"
printf '#define audio_genre_sort TRUE\n#define audio_year_sort TRUE\n#define audio_artist_sort TRUE\n#define audio_group_sort TRUE\n' >> "$ASB/zipscript/conf/zsconfig.h"
if ( cd "$ASB/zipscript/src" && rm -f audiosort zipscript-c rescan audiosort.o audiosort-bin.o && make -j"$(nproc)" audiosort zipscript-c rescan ) >"$ASB/as.log" 2>&1; then
	mkdir -p "$SITE/incoming/music.by.genre" "$SITE/incoming/music.by.year" \
		"$SITE/incoming/music.by.artist" "$SITE/incoming/music.by.group"

	# A CD1/ subdir must be sorted under its release, not as a release called "CD1"
	for sorter in audiosort zipscript-c rescan; do
		rel="Multi_Artist-Multi_Album-2010-$(echo "$sorter" | tr -d -)"
		dcd="$(mkrel incoming/mp3 "$rel")/CD1"
		mkdir -p "$dcd"
		cp "$d/01-song.mp3" "$dcd/01-song.mp3"
		printf '01-song.mp3 %s\n' "$(crc32hex "$dcd/01-song.mp3")" > "$dcd/00-a.sfv"
		case $sorter in
			audiosort) noasan "audiosort in CD1/ runs clean" "$ASB/zipscript/src/audiosort" "$dcd";;
			zipscript-c) ( BIN="$ASB/zipscript/src"; upload "$dcd" 00-a.sfv; upload "$dcd" 01-song.mp3 ) >"$WORK/_cd" 2>&1;;
			rescan) # non-glftpd builds take user, group, tagline, section and cwd first
				if [ "$MODE" = cuftpd ]; then set -- tester testgrp tag DEFAULT "$dcd" --normal; else set --; fi
				( cd "$dcd" && "$ASB/zipscript/src/rescan" "$@" ) >"$WORK/_cd" 2>&1;;
		esac
		link="$SITE/incoming/music.by.year/2010/$rel"
		ok "[ -L '$link' ] && [ '$link/CD1' -ef '$dcd' ]" "$sorter in CD1/ links the release dir"
		ok "[ ! -L '$SITE/incoming/music.by.year/2010/CD1' ]" "$sorter in CD1/ does not create a CD1 link"
		rm -f "$SITE/incoming/music.by.year/2010/CD1"
	done
	noasan "audiosort with sorting enabled runs clean" "$ASB/zipscript/src/audiosort" "$d"
	ok "[ -L '$SITE/incoming/music.by.genre/Rock/Sort_Artist-Sort_Album-2010-GRP' ]" "audiosort created genre symlink"
	ok "[ -L '$SITE/incoming/music.by.year/2010/Sort_Artist-Sort_Album-2010-GRP' ]" "audiosort created year symlink"
	ok "[ -L '$SITE/incoming/music.by.artist/S/Sort_Artist-Sort_Album-2010-GRP' ]" "audiosort created artist symlink"
	ok "[ -L '$SITE/incoming/music.by.group/GRP/Sort_Artist-Sort_Album-2010-GRP' ]" "audiosort created group symlink"

	# Empty dir (no audio files) and empty argv[1] must not crash or read uninitialized info
	dempty=$(mkrel incoming/mp3 Empty_Dir-2010-GRP)
	noasan "audiosort skips directory with no audio files cleanly" "$ASB/zipscript/src/audiosort" "$dempty"
	noasan "audiosort handles empty argv[1] without buffer under-read" sh -c "cd '$dempty' && '$ASB/zipscript/src/audiosort' ''"

	# Existing lowercase group dir (plain and _INT), with leak detection on
	dbar=$(mkrel incoming/mp3 Sort_Artist-Sort_Album-2010-BAR)
	cp "$d/01-song.mp3" "$dbar/01-song.mp3"
	mkdir -p "$SITE/incoming/music.by.group/bar"
	noasan "audiosort with existing nocase group dir runs clean" env ASAN_OPTIONS=detect_leaks=1 "$ASB/zipscript/src/audiosort" "$dbar"
	ok "[ -L '$SITE/incoming/music.by.group/bar/Sort_Artist-Sort_Album-2010-BAR' ]" "audiosort matched existing lowercase group dir"

	dint=$(mkrel incoming/mp3 Sort_Artist-Sort_Album-2010-FOO_INT)
	cp "$d/01-song.mp3" "$dint/01-song.mp3"
	mkdir -p "$SITE/incoming/music.by.group/foo"
	noasan "audiosort _INT release with existing nocase group dir runs clean" env ASAN_OPTIONS=detect_leaks=1 "$ASB/zipscript/src/audiosort" "$dint"
	ok "[ -L '$SITE/incoming/music.by.group/foo/Sort_Artist-Sort_Album-2010-FOO_INT' ]" "audiosort stripped _INT and matched existing group dir case-insensitively"
else
	_no "rebuild audiosort with sorting enabled" "$(grep -m1 -E 'error|undefined' "$ASB/as.log")"
fi
rm -rf "$ASB"

# 3b. dizreader unit regressions
if link_harness "$TESTDIR/fixtures/h_diz.c" "$WORK/h_diz"; then
	diz_saved_pwd=$PWD
	cd "$(mktemp -d -p "$WORK")"
	noasan "dizreader.c unit regressions (missing diz, CRLF, CP437, whitespace)" "$WORK/h_diz"
	cd "$diz_saved_pwd"
fi

# 4. Multi-disk ZIP release completion (2/2 disks)
if command -v zip >/dev/null && command -v unzip >/dev/null; then
	zd=$(mkrel incoming/0day Multi.Zip-GRP)
	zsrc=$(mktemp -d -p "$WORK")
	printf 'Multi Zip\n[01/02]\n' > "$zsrc/file_id.diz"
	echo disk1 > "$zsrc/d1.bin"
	echo disk2 > "$zsrc/d2.bin"
	( cd "$zsrc" && zip -q "$zd/disk1.zip" file_id.diz d1.bin && zip -q "$zd/disk2.zip" d2.bin )
	: > "$LOGF"
	noasan "multi-disk zip disk 1 accepted" upload "$zd" disk1.zip
	ok "ls '$zd' | grep -q ' 50% Complete'" "multi-disk zip shows 50% after 1/2 disks"
	noasan "multi-disk zip disk 2 completes release" upload "$zd" disk2.zip
	ok "ls '$zd' | grep -qi 'COMPLETE'" "multi-disk zip created COMPLETE bar"
	ok "grep -q 'COMPLETE' '$LOGF' && grep -q 'Multi.Zip-GRP' '$LOGF'" "multi-disk zip announced COMPLETE"
	rm -rf "$zsrc"
fi

# 5. ng-undupe and ng-deldir functional record checks (glftpd and cuftpd builds)
if [ -x "$BIN/ng-undupe" ]; then
	python3 - "$WORK/ftp-data/logs/dupefile" <<'PY'
import struct, sys
rec = lambda name: struct.pack('<256si25s3x', name.encode(), 1700000000, b'tester')
open(sys.argv[1], 'wb').write(rec('drop.r00') + rec('keep.r00'))
PY
	noasan "ng-undupe removes matching dupefile record" "$BIN/ng-undupe" drop.r00
	ok "python3 -c \"d=open('$WORK/ftp-data/logs/dupefile','rb').read(); names=[d[i:i+256].split(b'\\0',1)[0].decode() for i in range(0,len(d),288)]; assert names==['keep.r00'], names\"" \
		"ng-undupe kept only non-matching dupefile records"
fi

if [ -x "$BIN/ng-deldir" ]; then
	python3 - "$WORK/ftp-data/logs/dirlog" <<'PY'
import struct, sys
# gl202-64 / default dirlog: uint16 status, int32 uptime, uint16 uid, gid, files, uint64 bytes, 255s dirname, 8s dummy (pack(4))
def rec(status, name):
    return struct.pack('<H2xiHHH2xQ255s8s1x', status, 1700000000, 100, 100, 5, 1024, name.encode(), b'')
open(sys.argv[1], 'wb').write(rec(0, '/site/test/Drop-GRP') + rec(0, '/site/test/Keep-GRP'))
PY
	noasan "ng-deldir marks matching dirlog entry as deleted" "$BIN/ng-deldir" "/site/test/Drop-GRP"
	ok "python3 -c \"import struct; d=open('$WORK/ftp-data/logs/dirlog','rb').read(); sz=struct.calcsize('<H2xiHHH2xQ255s8s1x'); s=[struct.unpack_from('<H',d,i)[0] for i in range(0,len(d),sz)]; assert s==[3,0], s\"" \
		"ng-deldir set status=3 on target and preserved status=0 on other entry"
fi

# 6. showlog valid dirlog & nukelog output (glftpd build)
if [ -x "$TREE/sitebot/src/showlog" ]; then
	sl="$WORK/showlog_valid"
	rm -rf "$sl"
	mkdir -p "$sl/ftp-data/logs"
	printf 'rootpath %s\ndatapath /ftp-data\n' "$sl" > "$sl/glftpd.conf"
	python3 - "$sl/ftp-data/logs/dirlog" "$sl/ftp-data/logs/nukelog" <<'PY'
import struct, sys
dir_rec = struct.pack('<H2xiHHH2xQ255s8s1x', 0, 1700000000, 100, 100, 10, 2048000, b'/site/test/New.Rel-GRP', b'')
open(sys.argv[1], 'wb').write(dir_rec)
# nukelog (pack(4)): uint16 status, pad2, int32 nuketime, 12s nuker, 12s unnuker, 12s nukee, uint16 mult, pad2, float bytes, 60s reason, 255s dirname, 8s dummy, pad1
nuke_rec = struct.pack('<H2xi12s12s12sH2xf60s255s8s1x', 0, 1700000000, b'op', b'', b'bad', 3, 12.5, b'bad.release', b'/site/test/Nuked.Rel-GRP', b'')
open(sys.argv[2], 'wb').write(nuke_rec)
PY
	noasan "showlog -l reads valid dirlog" "$TREE/sitebot/src/showlog" -l -m 5 -r "$sl/glftpd.conf"
	ok "grep -q 'New.Rel-GRP' '$WORK/_out'" "showlog -l printed the dirlog release"
	noasan "showlog -n reads valid nukelog" "$TREE/sitebot/src/showlog" -n -m 5 -r "$sl/glftpd.conf"
	ok "grep -q 'Nuked.Rel-GRP' '$WORK/_out'" "showlog -n printed the nukelog release"
	rm -rf "$sl"
fi

# 7. sitewho smoke test (glftpd build)
if [ -x "$TREE/sitewho/sitewho" ]; then
	noasan "sitewho --raw runs clean without SHM" "$TREE/sitewho/sitewho" --raw
	noasan "sitewho --nbw runs clean without SHM" "$TREE/sitewho/sitewho" --nbw
	noasan "sitewho single-user lookup runs clean" "$TREE/sitewho/sitewho" nobody
	swdir="$WORK/sw_nogrp"; rm -rf "$swdir"; mkdir -p "$swdir"
	cp "$TREE/sitewho/sitewho" "$swdir/sitewho"
	printf 'glrootpath = %s\ngrp_path = /nonexistent/group\nipc_key = 0x0000DEAD\n' "$swdir" > "$swdir/sitewho.conf"
	noasan "sitewho with missing grp_path does not read uninitialized memory" "$swdir/sitewho" --raw
	# short final line (< 17 bytes) + omitted string options with debug = 1 must not heap-over-read or pass NULL to printf
	printf 'debug = 1\n' > "$swdir/sitewho.conf"
	noasan "sitewho short config with debug=1 does not heap-over-read" "$swdir/sitewho" --raw
	# directive starting at byte offset 32 (32-byte first line) must not have its first char stripped
	printf 'glrootpath = /12345678901234567\nheaderfile = /my_hdr\ndebug = 1\n' > "$swdir/sitewho.conf"
	noasan "sitewho parses directive at file offset 32" "$swdir/sitewho" --raw
	ok "grep -q 'DEBUG: header=\"/my_hdr\"' '$WORK/_out'" "sitewho preserved headerfile key at byte offset 32"

	# sitewho --json without SHM (all users and single user)
	printf 'glrootpath = %s\ngrp_path = /etc/group\nipc_key = 0x0000DEAD\nmaxusers = 25\n' "$swdir" > "$swdir/sitewho.conf"
	noasan "sitewho --json runs clean without SHM" env ASAN_OPTIONS=detect_leaks=1 "$swdir/sitewho" --json
	ok "python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); assert d[\"users\"]==[] and d[\"totals\"][\"online\"]==0 and d[\"totals\"][\"max_users\"]==25' '$WORK/_out'" "sitewho --json emits valid empty JSON without SHM"
	noasan "sitewho --json <user> runs clean without SHM" env ASAN_OPTIONS=detect_leaks=1 "$swdir/sitewho" --json nobody
	ok "python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); assert d[\"users\"]==[] and d[\"totals\"][\"online\"]==0' '$WORK/_out'" "sitewho --json <user> emits valid empty JSON without SHM"

	# sitewho --json against a real populated SysV SHM segment (upload/download/idle/hidden + escaping)
	mkdir -p "$swdir/etc" "$swdir/site/rel"
	printf 'staff:x:100:\nusers:x:200:\n' > "$swdir/etc/group"
	dd if=/dev/zero of="$swdir/site/rel/dl.bin" bs=1024 count=2048 2>/dev/null
	cat > "$swdir/mkshm.c" <<'EOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/time.h>
#include <unistd.h>
#include "structonline.h"
int main(int argc, char **argv) {
	if (argc == 3 && !strcmp(argv[1], "rm"))
		return shmctl(atoi(argv[2]), IPC_RMID, NULL) != 0;
	key_t k = (key_t)strtol(argv[1], NULL, 16);
	int id = shmget(k, 4 * sizeof(struct ONLINE), IPC_CREAT | IPC_EXCL | 0600);
	if (id == -1) { perror("shmget"); return 1; }
	struct ONLINE *u = shmat(id, NULL, 0);
	if (u == (void *)-1) { perror("shmat"); shmctl(id, IPC_RMID, NULL); return 1; }
	memset(u, 0, 4 * sizeof(struct ONLINE));
	struct timeval now; gettimeofday(&now, NULL);
	/* 0: uploader with quotes, backslash, control byte \002, valid UTF-8, and Latin-1 0xe9 */
	u[0].procid = 1001; u[0].groupid = 100; u[0].login_time = now.tv_sec - 125;
	u[0].tstart.tv_sec = now.tv_sec - 10; u[0].tstart.tv_usec = now.tv_usec;
	u[0].bytes_xfer = 10485760ULL;
	strcpy(u[0].username, "alice");
	strcpy(u[0].tagline, "say \"hi\" \\ \002bold\002 caf\xc3\xa9 \xe9");
	strcpy(u[0].status, "STOR r00\"file.rar");
	strcpy(u[0].currentdir, "/site/rel");
	/* 1: downloader (50% of 2 MiB file) */
	u[1].procid = 1002; u[1].groupid = 200; u[1].login_time = now.tv_sec - 60;
	u[1].tstart.tv_sec = now.tv_sec - 5; u[1].tstart.tv_usec = now.tv_usec;
	u[1].bytes_xfer = 1048576ULL;
	strcpy(u[1].username, "bob");
	strcpy(u[1].tagline, "leecher");
	strcpy(u[1].status, "RETR dl.bin");
	strcpy(u[1].currentdir, "/site/rel/dl.bin");
	/* 2: idler */
	u[2].procid = 1003; u[2].groupid = 200; u[2].login_time = now.tv_sec - 400;
	u[2].tstart.tv_sec = now.tv_sec - 120; u[2].tstart.tv_usec = now.tv_usec;
	strcpy(u[2].username, "carol");
	strcpy(u[2].tagline, "away");
	strcpy(u[2].status, "NOOP");
	strcpy(u[2].currentdir, "/site");
	/* 3: hidden user */
	u[3].procid = 1004; u[3].groupid = 100; u[3].login_time = now.tv_sec - 50;
	u[3].tstart.tv_sec = now.tv_sec - 5; u[3].tstart.tv_usec = now.tv_usec;
	strcpy(u[3].username, "ghost");
	strcpy(u[3].tagline, "hidden");
	strcpy(u[3].status, "LIST");
	strcpy(u[3].currentdir, "/site");
	shmdt(u);
	printf("%d\n", id);
	return 0;
}
EOF
	if ( cd "$TREE/sitewho" && F=$(sed -n 's/^CFLAGS=//p' Makefile) && \
	     ${CC:-gcc} $F -Wno-error -I. "$swdir/mkshm.c" -o "$swdir/mkshm" ) >"$swdir/mkshm.log" 2>&1; then
		ipckey=$(printf '0x%08x' $((0x5a000000 + ($$ % 0xffff))))
		shmid=$("$swdir/mkshm" "$ipckey" 2>"$swdir/mkshm.err") || shmid=""
		if [ -n "$shmid" ]; then
			printf 'glrootpath = %s\ngrp_path = /etc/group\nipc_key = %s\nhiddenusers = ghost\ncount_hidden = false\nidle_barrier = 30\nmaxusers = 20\n' "$swdir" "$ipckey" > "$swdir/sitewho.conf"
			cat > "$swdir/check_json.py" <<'PY'
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8"))
assert len(d["users"]) == 3, d["users"]
u0, u1, u2 = d["users"]
assert u0["username"] == "alice" and u0["group"] == "staff" and u0["state"] == "upload", u0
assert u0["tagline"] == 'say "hi" \\ \x02bold\x02 caf\u00e9 \u00e9', repr(u0["tagline"])
assert u0["filename"] == 'r00"file.rar' and u0["bytes_xfer"] == 10485760 and u0["percent"] is None and u0["speed_kbps"] > 0, u0
assert u1["username"] == "bob" and u1["group"] == "users" and u1["state"] == "download", u1
assert 49.0 <= u1["percent"] <= 51.0 and u1["filename"] == "dl.bin", u1
assert u2["username"] == "carol" and u2["state"] == "idle" and u2["idle_seconds"] >= 115 and u2["percent"] is None, u2
t = d["totals"]
assert t["uploads"] == 1 and t["downloads"] == 1 and t["transfers"] == 2 and t["idlers"] == 1 and t["browsers"] == 0 and t["online"] == 3, t
PY
			noasan "sitewho --json reads live SHM with LSan" env ASAN_OPTIONS=detect_leaks=1 "$swdir/sitewho" --json
			ok "python3 '$swdir/check_json.py' '$WORK/_out'" "sitewho --json outputs valid RFC 8259 JSON with escaping, states, percent, and hidden filtering"
			noasan "sitewho --json alice filters single user with LSan" env ASAN_OPTIONS=detect_leaks=1 "$swdir/sitewho" --json alice
			ok "python3 -c 'import json,sys; d=json.load(open(sys.argv[1], encoding=\"utf-8\")); assert len(d[\"users\"])==1 and d[\"users\"][0][\"username\"]==\"alice\" and d[\"totals\"][\"online\"]==1' '$WORK/_out'" "sitewho --json <user> returns only matching user"
			"$swdir/mkshm" rm "$shmid" 2>/dev/null || true
		else
			skip "shmget unavailable in this environment ($(cat "$swdir/mkshm.err" 2>/dev/null))"
		fi
	else
		_no "build sitewho SHM test helper" "$(grep -m1 -E 'error|undefined' "$swdir/mkshm.log")"
	fi
	rm -rf "$swdir"
fi

# 8. fluffer_owner() xattr self-test (fluffer mode)
if [ "$MODE" = fluffer ]; then
	xdir="$WORK/xattr_test"
	mkdir -p "$xdir"
	if python3 -c "import os; p='$xdir/.probe'; open(p,'w').close(); os.setxattr(p,'user.probe',b'1'); os.unlink(p)" 2>/dev/null; then
		if ( cd "$BIN" && F=$(sed -n 's/^CFLAGS=//p' Makefile) && L=$(sed -n 's/^LDFLAGS=//p' Makefile) && \
		     ${CC:-gcc} $F -Wno-error test_fluffer_owner.c zsfunctions.o ../../lib/strl/strlcpy.o \
		     -Wl,--unresolved-symbols=ignore-all $L -o "$WORK/t_fluffer_owner" ) >"$WORK/tfo.log" 2>&1; then
			noasan "fluffer_owner() xattr self-test passes" sh -c "cd '$xdir' && '$WORK/t_fluffer_owner'"
			ok "grep -q 'all checks passed' '$WORK/_out'" "fluffer_owner() verified 56B, 40B, truncated, and legacy xattrs"
		else
			_no "build test_fluffer_owner" "$(grep -m1 -E 'error|undefined' "$WORK/tfo.log")"
		fi
	else
		skip "filesystem at $WORK does not support user.* xattrs"
	fi
	rm -rf "$xdir"
fi

summary
