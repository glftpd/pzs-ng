#!/bin/bash
# SFV release: good CRC accepted, wrong CRC flagged, race completes and is announced.
. "$TESTDIR/lib.sh"

d=$(mkrel test Good.Release-GRP)
stage=$(mktemp -d -p "$WORK")	# files arrive one by one, like real uploads
for n in 1 2; do echo "data-$n" > "$stage/test.r0$n"; done
printf 'test.r01 %s\r\ntest.r02 %s\r\n' "$(crc32hex "$stage/test.r01")" "$(crc32hex "$stage/test.r02")" > "$d/release.sfv"
: > "$LOGF"
ino=$(stat -c %i "$d/release.sfv")
run_zs release.sfv "$d" 0 >"$WORK/o0" 2>&1
ok "[ -f '$STORAGE$d/sfvdata' ]" "sfv parsed into sfvdata"
ok "ls '$d' | grep -q -- '-missing'" "-missing markers created for the sfv's files"
# the ftpd stamps the owner xattr through its still-open fd: the cleanup must keep the inode
ok "[ \"\$(stat -c %i '$d/release.sfv')\" = '$ino' ]" "sfv cleanup rewrites the .sfv in place (same inode)"
ok "grep -qi '^test.r01 ' '$d/release.sfv' && grep -qi '^test.r02 ' '$d/release.sfv' && [ ! -e '$d/.tmpsfv' ]" "cleaned .sfv keeps its entries, no .tmpsfv left"
cp "$stage/test.r01" "$d/"; U=racer1 upload "$d" test.r01 >"$WORK/o1" 2>&1; rc=$?
ok "[ $rc -eq 0 ]" "matching-CRC upload accepted (exit 0)"
ok "grep -qi 'CRC-Check: oK' '$WORK/o1'" "CRC check reported ok"
ok "[ ! -e '$d/test.r01-missing' ]" "-missing marker removed on upload"
ok "ls '$d' | grep -q ' 50% Complete'" "status bar shows 50% after one of two files"
cp "$stage/test.r02" "$d/"; U=racer2 G=grp2 upload "$d" test.r02 >"$WORK/o2" 2>&1
ok "ls '$d' | grep -qi 'complete'" "completion status bar created"
ok "grep -q 'COMPLETE' '$LOGF' && grep -q 'Good.Release-GRP' '$LOGF'" "race complete announced in glftpd.log"
ok "grep -q 'racer1' '$LOGF' && grep -q 'racer2' '$LOGF'" "both racers appear in the announces"

d2=$(mkrel test Bad.Release-GRP)
echo "the-real-bytes" > "$d2/bad.r00"
printf 'bad.r00 DEADBEEF\r\n' > "$d2/release.sfv"
run_zs release.sfv "$d2" 0 >/dev/null 2>&1
upload "$d2" bad.r00 >"$WORK/o3" 2>&1; rc=$?
ok "[ $rc -ne 0 ]" "wrong-CRC upload rejected (non-zero exit)"
ok "ls '$d2' | grep -q '  0% Complete'" "wrong-CRC file not counted (still 0%)"

# a second, different .sfv in the same release is refused
echo "other" > "$d/other.sfv"
run_zs other.sfv "$d" 0 >"$WORK/o4" 2>&1; rc=$?
ok "[ $rc -ne 0 ]" "a second .sfv is refused"

# the in-place sfv cleanup must never write through a symlink or a hardlink
d3=$(mkrel test Link.Release-GRP)
printf '; comment\r\nlink.r00 DEADBEEF\r\n' > "$WORK/victim"; cp "$WORK/victim" "$WORK/victim.orig"
ln -s "$WORK/victim" "$d3/release.sfv"
run_zs release.sfv "$d3" 0 >/dev/null 2>&1
ok "cmp -s '$WORK/victim' '$WORK/victim.orig' && [ -L '$d3/release.sfv' ]" "symlinked .sfv: target not rewritten"
d4=$(mkrel test Hard.Release-GRP)
ln "$WORK/victim" "$d4/release.sfv"
run_zs release.sfv "$d4" 0 >/dev/null 2>&1
ok "cmp -s '$WORK/victim' '$WORK/victim.orig'" "hardlinked .sfv: shared inode not rewritten"
# a .tmpsfv that could not be written in full (disk full, quota; here a 4 KiB file size
# limit, with SIGXFSZ ignored so that write() fails) must not replace the .sfv
d5=$(mkrel test Full.Release-GRP)
for n in $(seq 1000 1399); do printf 'file.%s DEADBEEF\r\n' "$n"; done > "$d5/release.sfv"
cp "$d5/release.sfv" "$WORK/full.orig"
( trap '' XFSZ; ulimit -f 4; run_zs release.sfv "$d5" 0 ) >/dev/null 2>&1
ok "cmp -s '$d5/release.sfv' '$WORK/full.orig' && [ ! -e '$d5/.tmpsfv' ]" "short write while cleaning: .sfv left as uploaded"

# race times: sub-second.  The file is born 0.4s before its last write; at SPEED=1000
# its size alone says 0.195s, so the birth time (where the filesystem has one) wins.
d=$(mkrel test Time.Release-GRP)
head -c 200000 /dev/urandom > "$d/t.r00"; sleep 0.4; printf x >> "$d/t.r00"
printf 't.r00 %s\r\n' "$(crc32hex "$d/t.r00")" > "$d/time.sfv"
run_zs time.sfv "$d" 0 >/dev/null 2>&1; upload "$d" t.r00 >/dev/null 2>&1
grep 'Time.Release-GRP' "$LOGF" | grep COMPLETE > "$WORK/_time"
ok "grep -qE '\{0\.[0-9]{3}s\}' '$WORK/_time'" "a short race is announced with its sub-second duration"
if [ "$(stat -c %W "$d/t.r00" 2>/dev/null || echo 0)" -gt 0 ]; then
	ok "grep -qE '\{0\.[4-9][0-9]{2}s\}' '$WORK/_time'" "the duration comes from the file's birth time"
else
	ok "grep -qE '\{0\.19[0-9]s\}' '$WORK/_time'" "without a birth time the duration comes from size and speed"
fi

# a birth time far from what size and speed say is not used (a resumed upload keeps the
# birth time of its first attempt): born 1.6s before the last write, 0.195s by speed
d=$(mkrel test Resume.Release-GRP)
head -c 200000 /dev/urandom > "$d/t.r00"; sleep 1.6; printf x >> "$d/t.r00"
printf 't.r00 %s\r\n' "$(crc32hex "$d/t.r00")" > "$d/time.sfv"
run_zs time.sfv "$d" 0 >/dev/null 2>&1; upload "$d" t.r00 >/dev/null 2>&1
ok "grep 'Resume.Release-GRP' '$LOGF' | grep COMPLETE | grep -qE '\{0\.19[0-9]s\}'" "an implausible birth time falls back to size and speed"

# the same at the other end: a file put in place in an instant was not sent that fast.
# Born 0.05s before the last write, 1.855s by speed
d=$(mkrel test Copied.Release-GRP)
head -c 1900000 /dev/urandom > "$d/t.r00"; sleep 0.05; printf x >> "$d/t.r00"
printf 't.r00 %s\r\n' "$(crc32hex "$d/t.r00")" > "$d/time.sfv"
run_zs time.sfv "$d" 0 >/dev/null 2>&1; upload "$d" t.r00 >/dev/null 2>&1
ok "grep 'Copied.Release-GRP' '$LOGF' | grep COMPLETE | grep -qE '\{1\.85[0-9]s\}'" "a file copied into place is timed by size and speed"

# >= 4 GiB file: duration must use the full 64-bit size, not (unsigned int)size
d3=$(mkrel test Large.File-GRP)
truncate -s 5368709120 "$d3/big.r00"
printf 'big.r00 12345678\r\n' > "$d3/release.sfv"
: > "$LOGF"
run_zs release.sfv "$d3" 0 >/dev/null 2>&1
noasan "zipscript-c accepts a 5 GiB file" run_zs big.r00 "$d3" 12345678
ok "grep 'Large.File-GRP' '$LOGF' | grep -q '1h27m22'" "5 GiB at 1000 KB/s records 5242s duration (not truncated 1048s)"
ok "grep 'Large.File-GRP' '$LOGF' | grep -q '{1h27m22s}'" "a duration over a minute is announced in whole seconds"
rm -f "$d3/big.r00"

# sfv parsing: repeated names count once, files already there (also with another case
# or separator) get no -missing marker, and the names keep their order
d4=$(mkrel test Names.Release-GRP)
: > "$d4/Some_File.r00"
printf '%s 12345678\r\n' b.r01 some.file.r00 a.r02 B.R01 b.r01 c.r03 a.r02 > "$d4/release.sfv"
run_zs release.sfv "$d4" 0 >/dev/null 2>&1
ok "[ \"\$(grep -aoE '(some.file|[a-c])\.r0[0-3]' '$STORAGE$d4/sfvdata' | tr '\n' ' ')\" = 'b.r01 some.file.r00 a.r02 c.r03 ' ]" "repeated sfv names are stored once, in order"
ok "[ \"\$(cd '$d4' && ls | grep -- '-missing' | tr '\n' ' ')\" = 'a.r02-missing b.r01-missing c.r03-missing ' ]" "only absent files get a -missing marker"

# unlink_missing(): uploading a good file removes both lenient -missing and .bad markers
d5=$(mkrel test Markers.Release-GRP)
echo "good-data" > "$stage/b.r01"
printf 'b.r01 %s\r\n' "$(crc32hex "$stage/b.r01")" > "$d5/release.sfv"
run_zs release.sfv "$d5" 0 >/dev/null 2>&1
mv "$d5/b.r01-missing" "$d5/B_r01-missing"
: > "$d5/B_R01.bad"
cp "$stage/b.r01" "$d5/"
upload "$d5" b.r01 >/dev/null 2>&1
ok "[ ! -e '$d5/B_r01-missing' ] && [ ! -e '$d5/B_R01.bad' ]" "upload removes lenient -missing and .bad markers"

summary
