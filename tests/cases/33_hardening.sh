#!/bin/bash
# Regressions for the parser, path and symlink hardening fixes, each triggered for real under ASan/UBSan.
. "$TESTDIR/lib.sh"

# racer cap: more distinct uploaders than the helpers used to reserve slots for (30)
d=$(mkrel test Many.Racers-GRP)
stage=$(mktemp -d -p "$WORK")
: > "$d/release.sfv"
for n in $(seq 1 40); do echo "racer-$n" > "$stage/f$n.r$n"; printf 'f%s.r%s %s\r\n' "$n" "$n" "$(crc32hex "$stage/f$n.r$n")" >> "$d/release.sfv"; done
run_zs release.sfv "$d" 0 >/dev/null 2>&1
for n in $(seq 1 40); do cp "$stage/f$n.r$n" "$d/"; U="racer$n" upload "$d" "f$n.r$n" >/dev/null 2>&1; done
ok "ls '$d' | grep -q COMPLETE" "release with 40 distinct uploaders completed"
# racestats takes the release path relative to the site root and chdir()s into it
noasan "racestats reads a race with 40 distinct uploaders, no leak" env ASAN_OPTIONS=detect_leaks=1 sh -c "cd / && '$BIN/racestats' '${d#/}'"
ok "grep -q 'racer40' '$WORK/_out'" "racestats listed the 40th racer"
if [ "$MODE" != cuftpd ]; then
	noasan "rescan reads a race with 40 distinct uploaders" sh -c "cd '$d' && '$BIN/rescan'"
fi

# racestats: a path argument that fits PATH_MAX alone but not with the storage prefix
long=$(python3 -c "print('/'.join(['r'*200]*20))")
( cd "$WORK" && mkdir -p "$long" )
noasan "racestats: long path plus storage prefix does not overflow" sh -c "cd '$WORK' && '$BIN/racestats' '$long'"
rm -rf "$WORK/rrrr"*

# zip names starting with '-' reach unzip as a file, not an option
if command -v zip >/dev/null && command -v unzip >/dev/null; then
	d=$(mkrel test Dash.Zip-GRP)
	src=$(mktemp -d -p "$WORK"); echo data > "$src/a.txt"; ( cd "$src" && zip -q "$d/-t.zip" a.txt )
	upload "$d" -t.zip >"$WORK/o_dash" 2>&1; rc=$?
	ok "[ $rc -eq 0 ] && grep -qi 'ZiP integrity: oK' '$WORK/o_dash'" "a valid zip named '-t.zip' is tested as a file"
fi

# ng-undupe / ng-deldir: a symlink planted at the old predictable temp name
for h in ng-undupe:dupefile ng-deldir:dirlog; do
	bin=${h%%:*} db=${h#*:}
	[ -x "$BIN/$bin" ] || continue
	echo precious > "$WORK/victim.$db"
	: > "$WORK/ftp-data/logs/$db"
	ln -sfn "$WORK/victim.$db" "$STORAGE/$db.$(id -u)"
	noasan "$bin runs with a symlink planted at its old temp name" "$BIN/$bin" some.release
	ok "[ \"\$(cat '$WORK/victim.$db')\" = precious ]" "$bin did not write through the planted symlink"
	ok "[ -f '$WORK/ftp-data/logs/$db' ] && [ ! -L '$WORK/ftp-data/logs/$db' ]" "$bin left $db a regular file"
	rm -f "$STORAGE/$db.$(id -u)"

	# write failure (EFBIG via RLIMIT_FSIZE): abort without truncating the db
	python3 -c "import sys; open(sys.argv[1],'wb').write(b'R'*8640)" "$WORK/ftp-data/logs/$db"
	cp "$WORK/ftp-data/logs/$db" "$WORK/orig.$db"
	( trap '' XFSZ; ulimit -f 4; "$BIN/$bin" "not-there" ) >"$WORK/_out" 2>&1; rc=$?
	ok "[ $rc -ne 0 ]" "$bin returns non-zero when rewriting $db hits a write error"
	ok "cmp -s '$WORK/orig.$db' '$WORK/ftp-data/logs/$db'" "$bin leaves $db intact after a write error"
	rm -f "$WORK/orig.$db"
done

# ng-undupe: wait for glftpd's fcntl write lock on dupefile so concurrent appends aren't lost
if [ -x "$BIN/ng-undupe" ]; then
	python3 - "$BIN/ng-undupe" "$WORK/ftp-data/logs/dupefile" >"$WORK/_out" 2>&1 <<'PY'
import fcntl, struct, subprocess, sys, time
binpath, db = sys.argv[1], sys.argv[2]
rec = lambda name: struct.pack('<256si25s3x', name.encode(), 1700000000, b'tester')
open(db, 'wb').write(rec('drop.r00') + rec('keep.r00'))
f = open(db, 'r+b')
fcntl.lockf(f.fileno(), fcntl.LOCK_EX)
p = subprocess.Popen([binpath, 'drop.r00'])
time.sleep(0.2)
waited = p.poll() is None
f.seek(0, 2)
f.write(rec('concurrent.r00'))
f.flush()
fcntl.lockf(f.fileno(), fcntl.LOCK_UN)
f.close()
rc = p.wait(timeout=10)
data = open(db, 'rb').read()
names = [data[i:i+256].split(b'\0', 1)[0].decode() for i in range(0, len(data), 288)]
ok = waited and rc == 0 and names == ['keep.r00', 'concurrent.r00']
print(f"waited={waited} rc={rc} names={names}")
sys.exit(0 if ok else 1)
PY
	rc=$?
	ok "[ $rc -eq 0 ]" "ng-undupe waits for fcntl F_WRLCK on dupefile and preserves concurrent appends"
fi

# ng-chown: reject .. traversal, intermediate symlinks, and symlink targets with trailing '/'
if [ -x "$BIN/ng-chown" ]; then
	if ( cd "$BIN" && F=$(sed -n 's/^CFLAGS=//p' Makefile) && L=$(sed -n 's/^LDFLAGS=//p' Makefile) &&
	     ${CC:-gcc} $F -Dallow_uid_change_in_ng_chown=TRUE -Dallow_gid_change_in_ng_chown=TRUE \
	     -Dallow_files_chown_in_ng_chown=TRUE -Dallow_dir_chown_in_ng_chown=TRUE \
	     -Wno-error -o "$WORK/ng-chown-en" ng-chown.c $L ) >"$WORK/ng-chown.log" 2>&1; then
		cd_rel=$(mkrel test Chown.Rel-GRP)
		echo inside > "$cd_rel/inside.txt"
		echo outside > "$WORK/outside.txt"
		ln -sfn "$WORK" "$SITE/test/escape_dir"
		ln -sfn "$cd_rel" "$SITE/test/link_in"

		"$WORK/ng-chown-en" 1000 1000 1 1 0 1 - - "$SITE/test/../../outside.txt" >"$WORK/_out" 2>&1; rc=$?
		ok "[ $rc -ne 0 ] && grep -q 'not in allowed paths' '$WORK/_out'" "ng-chown rejects .. path traversal"
		"$WORK/ng-chown-en" 1000 1000 1 1 0 1 - - "$SITE/test/escape_dir/outside.txt" >"$WORK/_out" 2>&1; rc=$?
		ok "[ $rc -ne 0 ] && grep -q 'not in allowed paths' '$WORK/_out'" "ng-chown rejects intermediate symlink traversal"
		"$WORK/ng-chown-en" 1000 1000 1 1 0 1 - - "$SITE/test/link_in/" >"$WORK/_out" 2>&1; rc=$?
		ok "[ $rc -ne 0 ] && grep -q 'not in allowed paths' '$WORK/_out'" "ng-chown rejects symlink target with trailing slash"
		"$WORK/ng-chown-en" 1000 1000 1 1 0 1 - - "$cd_rel/inside.txt" >"$WORK/_out" 2>&1
		ok "! grep -q 'not in allowed paths' '$WORK/_out'" "ng-chown accepts a regular file inside an allowed dir"
		rm -f "$SITE/test/escape_dir" "$SITE/test/link_in" "$WORK/outside.txt"
	else
		_no "build ng-chown with allow_* enabled" "$(grep -m1 -E 'error|undefined' "$WORK/ng-chown.log")"
	fi
fi

# showlog: dirlog records whose name field has no terminator
if [ -x "$TREE/sitebot/src/showlog" ]; then
	sl="$WORK/showlog"; mkdir -p "$sl/ftp-data/logs"
	printf 'rootpath %s\ndatapath /ftp-data\n' "$sl" > "$sl/glftpd.conf"
	python3 -c "open('$sl/ftp-data/logs/dirlog','wb').write(b'A'*100000)"
	noasan "showlog: unterminated dirlog names don't over-read" "$TREE/sitebot/src/showlog" -l -s -m 3 -p '*' -r "$sl/glftpd.conf"
fi

# passchk: a 13-character DES passwd entry (2-byte salt, needs its terminator)
PC="$TREE/sitebot/src/passchk"
if [ -x "$PC" ]; then
	printf 'des:%s:100:100::/site:/bin/false\n' "$(python3 -c "print('ab'+'C'*11)")" > "$WORK/passwd.des"
	noasan "passchk: DES entry with a 2-byte salt" "$PC" des secret "$WORK/passwd.des"
	ok "grep -qx NOMATCH '$WORK/_out'" "passchk: DES entry checked (NOMATCH for a wrong password)"
fi

# the suite runs with leak detection off; check a plain upload with it on
ld=$(mkrel test Leak.Check-GRP); echo data > "$ld/a.r00"
printf 'a.r00 %s\r\n' "$(crc32hex "$ld/a.r00")" > "$ld/a.sfv"
ASAN_OPTIONS=detect_leaks=1 noasan "zipscript-c: sfv upload does not leak" upload "$ld" a.sfv
ASAN_OPTIONS=detect_leaks=1 noasan "zipscript-c: matching upload does not leak" upload "$ld" a.r00

# cleaner.sh: a symlink to another dir must not be descended into
cl="$WORK/cleaner"; rm -rf "$cl"; mkdir -p "$cl/tree" "$cl/other"
ln -s /nonexistent "$cl/other/dangling"; ln -s "$cl/other" "$cl/tree/link"
( cd "$cl/tree" && bash "$TREE/scripts/cleaner/cleaner.sh" ) >/dev/null 2>&1
ok "[ -L '$cl/other/dangling' ]" "cleaner.sh left another dir's links alone"

# unit checks
if link_harness "$TESTDIR/fixtures/h_units.c" "$WORK/h_units3" -Dmark_file_as_bad=TRUE -Wl,--wrap=update_lock; then
	cd "$(mktemp -d -p "$WORK")"
	noasan "create_dirlist(): names filling the list to limit-1 bytes, no leak" env ASAN_OPTIONS=detect_leaks=1 "$WORK/h_units3" dirlist
	noasan "findfileextsub(): returned name is not freed memory" "$WORK/h_units3" extsub
fi
# plain build: ASan's stack layout would hide avinfo()'s uninitialised read
if BIN="$WORK/$MODE/zipscript/src" link_harness "$TESTDIR/fixtures/h_units.c" "$WORK/h_units3p" -Wl,--wrap=update_lock; then
	noasan "avinfo(): short avih read reports no stack garbage" "$WORK/h_units3p" avi
fi

# allow_error2_in_unzip: zipscript-c and rescan must accept unzip exit 2 and reject exit 3
UZ="$WORK/uz"
rm -rf "$UZ"; cp -a "$TREE" "$UZ"
cat > "$WORK/bin/fake_unzip" <<EOF
#!/bin/sh
exit "\$(cat "$WORK/fake_unzip.rc")"
EOF
chmod +x "$WORK/bin/fake_unzip"
sed -i '/define[ \t]*\(allow_error2_in_unzip\|unzip_bin\)[ \t]/d' "$UZ/zipscript/conf/zsconfig.h"
printf '#define allow_error2_in_unzip TRUE\n#define unzip_bin "%s/bin/fake_unzip"\n' "$WORK" >> "$UZ/zipscript/conf/zsconfig.h"
UBIN="$UZ/zipscript/src"
utargets="zipscript-c"
[ "$MODE" != cuftpd ] && utargets="zipscript-c rescan"
if ( cd "$UBIN" && for b in $utargets; do rm -f "$b" "$b.o"; done && make -j"$(nproc)" $utargets ) >"$WORK/uz.log" 2>&1; then
	ud=$(mkrel incoming/0day Unzip.Err2-GRP)
	echo "zipdata" > "$ud/ok.zip"
	echo 2 > "$WORK/fake_unzip.rc"
	BIN="$UBIN" upload "$ud" ok.zip >"$WORK/uz1.out" 2>&1; rc=$?
	ok "[ $rc -eq 0 ]" "zipscript-c accepts unzip exit 2 when allow_error2_in_unzip is TRUE"
	echo "baddata" > "$ud/bad.zip"
	echo 3 > "$WORK/fake_unzip.rc"
	BIN="$UBIN" upload "$ud" bad.zip >"$WORK/uz2.out" 2>&1; rc=$?
	ok "[ $rc -ne 0 ]" "zipscript-c rejects unzip exit 3 even when allow_error2_in_unzip is TRUE"
	if [ "$MODE" != cuftpd ]; then
		ud2=$(mkrel incoming/0day Unzip.Rescan-GRP)
		echo "zipdata" > "$ud2/ok.zip"
		echo 2 > "$WORK/fake_unzip.rc"
		noasan "rescan runs on zip with unzip exit 2" sh -c "cd '$ud2' && '$UBIN/rescan'"
		ok "[ -f '$ud2/ok.zip' ]" "rescan keeps zip on unzip exit 2 when allow_error2_in_unzip is TRUE"
		ud3=$(mkrel incoming/0day Unzip.RescanBad-GRP)
		echo "baddata" > "$ud3/bad.zip"
		echo 3 > "$WORK/fake_unzip.rc"
		noasan "rescan runs on zip with unzip exit 3" sh -c "cd '$ud3' && '$UBIN/rescan'"
		ok "[ ! -f '$ud3/bad.zip' ]" "rescan rejects zip on unzip exit 3 even when allow_error2_in_unzip is TRUE"
	fi
else
	_no "rebuild zipscript-c/rescan with allow_error2_in_unzip" "$(grep -m1 -E 'error|undefined' "$WORK/uz.log")"
fi
rm -rf "$UZ"
summary
