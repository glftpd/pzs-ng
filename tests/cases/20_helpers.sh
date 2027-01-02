#!/bin/bash
# The ftpd helpers on a real release: postdel (DELE), rescan, postunnuke (SITE UNNUKE),
# datacleaner (RMD).
. "$TESTDIR/lib.sh"
skip_if_mode cuftpd "the ftpd helpers take a different, cuftpd-specific argv contract; validate on a live cuftpd/wzd"
RS=$BIN/rescan; PD=$BIN/postdel; DC=$BIN/datacleaner; PU=$BIN/postunnuke

d=$(mkrel test Helper.Release-GRP)
stage=$(mktemp -d -p "$WORK")
for n in 1 2; do echo "helper-$n" > "$stage/f$n.r0$n"; done
printf 'f1.r01 %s\r\nf2.r02 %s\r\n' "$(crc32hex "$stage/f1.r01")" "$(crc32hex "$stage/f2.r02")" > "$d/release.sfv"
run_zs release.sfv "$d" 0 >/dev/null 2>&1
for n in 1 2; do cp "$stage/f$n.r0$n" "$d/"; upload "$d" "f$n.r0$n" >/dev/null 2>&1; done
ok "ls '$d' | grep -q 'COMPLETE'" "release complete before the helpers run"

# DELE: the ftpd removes the file, then runs postdel
rm "$d/f2.r02"
noasan "postdel handles a DELE" sh -c "cd '$d' && '$PD' 'DELE f2.r02' u1 g1"
ok "[ -e '$d/f2.r02-missing' ]" "postdel recreated the -missing marker"
ok "ls '$d' | grep -q ' 50% Complete'" "postdel dropped the release back to 50%"

noasan "rescan runs on the release" sh -c "cd '$d' && '$RS'"
ok "grep -q 'Missing: 1' '$WORK/_out'" "rescan reports the deleted file missing"
cp "$stage/f2.r02" "$d/"
noasan "rescan --normal runs after the file is back" sh -c "cd '$d' && '$RS' --normal"
ok "grep -q 'Passed : 2' '$WORK/_out'" "rescan passes both files"
ok "ls '$d' | grep -q 'COMPLETE'" "rescan marked the release complete again"

# DELE of a file whose extension is longer than three characters
for ext in flac mpeg; do
	l=$(mkrel test "Long.Ext.$ext-GRP")
	for n in 1 2; do echo "long-$ext-$n" > "$stage/f$n.$ext"; done
	printf "f1.$ext %s\r\nf2.$ext %s\r\n" "$(crc32hex "$stage/f1.$ext")" "$(crc32hex "$stage/f2.$ext")" > "$l/release.sfv"
	run_zs release.sfv "$l" 0 >/dev/null 2>&1
	for n in 1 2; do cp "$stage/f$n.$ext" "$l/"; upload "$l" "f$n.$ext" >/dev/null 2>&1; done
	ok "ls '$l' | grep -q 'COMPLETE'" ".$ext release complete before the DELE"
	rm "$l/f2.$ext"
	noasan "postdel handles a DELE of a .$ext" sh -c "cd '$l' && '$PD' 'DELE f2.$ext' u1 g1"
	ok "[ -e '$l/f2.$ext-missing' ]" "postdel recreated the .$ext -missing marker"
	ok "! ls '$l' | grep -q 'COMPLETE'" "postdel removed the .$ext complete bar"
	ok "[ ! -e '$STORAGE$l/headdata.lock' ]" "postdel released the lock after a .$ext"
done

# SITE UNNUKE: a nuke renamed the dir away from its race data; after the unnuke the
# ftpd runs postunnuke from the section dir with "site unnuke <rel>" to rebuild it
rm -rf "$STORAGE$d"
noasan "postunnuke runs for SITE UNNUKE" sh -c "cd '$SITE/test' && '$PU' 'site unnuke Helper.Release-GRP' u1 g1"
ok "! grep -qi 'Could not' '$WORK/_out'" "postunnuke gets past chdir()/getcwd()"
ok "[ -s '$STORAGE$d/racedata' ] && [ -s '$STORAGE$d/sfvdata' ]" "postunnuke rebuilt the race data"
ok "ls '$d' | grep -q 'COMPLETE'" "postunnuke restored the complete status"

# RMD: the ftpd removes the dir, then datacleaner drops its race data
rm -rf "$d"
ok "[ -d '$STORAGE$d' ]" "race data exists before RMD"
noasan "datacleaner handles an RMD" sh -c "cd '$SITE/test' && '$DC' 'RMD Helper.Release-GRP'"
ok "[ ! -d '$STORAGE$d' ]" "datacleaner removed the race data of the removed dir"

# DELE with a path, sent from outside the release dir (recursive deletes do this).  The
# bars belong to the daemon, so postdel is the only thing that can take them away.
# An absolute path is the client's view: below sitepath_dir.
for form in relative absolute; do
	d=$(mkrel test Path.$form-GRP)
	printf 'f1.r01 %s\r\n' "$(crc32hex "$stage/f1.r01")" > "$d/release.sfv"
	run_zs release.sfv "$d" 0 >/dev/null 2>&1
	cp "$stage/f1.r01" "$d/"; upload "$d" f1.r01 >/dev/null 2>&1
	ok "ls '$d' | grep -q 'COMPLETE'" "release complete before the DELE ($form path)"
	rm "$d/release.sfv"
	arg="Path.$form-GRP/release.sfv"; [ $form = absolute ] && arg="/test/$arg"
	noasan "postdel handles a DELE with a $form path" sh -c "cd '$SITE/test' && '$PD' 'DELE $arg' u1 g1"
	ok "! ls '$d' | grep -q 'COMPLETE'" "postdel removed the complete bar ($form path)"
	ok "[ ! -e '$STORAGE$d/sfvdata' ]" "postdel dropped the sfv data ($form path)"
done

# a ".." component is not followed: the ftpd and chdir() can disagree across a symlink
d=$(mkrel test Path.dotdot-GRP)
printf 'f1.r01 %s\r\n' "$(crc32hex "$stage/f1.r01")" > "$d/release.sfv"
run_zs release.sfv "$d" 0 >/dev/null 2>&1
cp "$stage/f1.r01" "$d/"; upload "$d" f1.r01 >/dev/null 2>&1
rm "$d/release.sfv"
noasan "postdel handles a DELE with a .. path" sh -c "cd '$SITE/test' && '$PD' 'DELE ../test/Path.dotdot-GRP/release.sfv' u1 g1"
ok "ls '$d' | grep -q 'COMPLETE'" "postdel left the release of a .. path alone"
# a DELE the ftpd refused leaves the file there: postdel must not remove it, and must
# not follow an absolute path out of the site
d=$(mkrel test Path.kept-GRP); echo keep > "$d/kept.r00"; mkdir -p "$WORK/outside"; echo keep > "$WORK/outside/victim"
noasan "postdel handles a DELE of a file that is still there" sh -c "cd '$d' && '$PD' 'DELE kept.r00' u1 g1"
ok "[ -e '$d/kept.r00' ]" "postdel left a file the ftpd did not delete"
noasan "postdel handles a DELE with a path outside the site" sh -c "cd '$d' && '$PD' 'DELE $WORK/outside/victim' u1 g1"
ok "[ -e '$WORK/outside/victim' ]" "postdel did not touch a file outside the site"

# DELE inside Sample/ with create_missing_sample_link on (off in the stock config, so
# the helpers are rebuilt with it): the (no-sample) indicator follows the samples left
SB=$WORK/$MODE-sample; rm -rf "$SB"; cp -a "$TREE" "$SB"
sed -i '/define[ \t]*\(create_missing_sample_link\|check_for_missing_sample_dirs\)[ \t]/d' "$SB/zipscript/conf/zsconfig.h"
printf '#define create_missing_sample_link TRUE\n#define check_for_missing_sample_dirs "%s/test/"\n' "$SITE" >> "$SB/zipscript/conf/zsconfig.h"
SBIN=$SB/zipscript/src
if ! ( cd "$SBIN" && for b in postdel rescan postunnuke; do rm -f $b $b.o; done && make -j"$(nproc)" postdel rescan postunnuke ) >"$SB/s.log" 2>&1; then
	_no "rebuild the helpers with create_missing_sample_link" "$(grep -m1 -E 'error|undefined' "$SB/s.log")"
else
	# samplerel SECTION NAME SFV-SUBDIR: complete release with Sample/x.mkv and Sample/y.mkv
	samplerel(){ s=$(mkrel "$1" "$2"); ind="$SITE/$1/(no-sample)-$2"; rm -f "$ind"; mkdir -p "$s/$3" "$s/Sample"
		cp "$stage/f1.r01" "$s/$3/"; printf 'f1.r01 %s\r\n' "$(crc32hex "$stage/f1.r01")" > "$s/$3/release.sfv"
		run_zs release.sfv "$s${3:+/$3}" 0 >/dev/null 2>&1; upload "$s${3:+/$3}" f1.r01 >/dev/null 2>&1
		for n in x y; do echo "$n" > "$s/Sample/$n.mkv"; upload "$s/Sample" "$n.mkv" >/dev/null 2>&1; done; }
	delsample(){ rm "$s/Sample/$1.mkv"; noasan "postdel handles a DELE in Sample/ ($2)" sh -c "cd '$s/Sample' && '$SBIN/postdel' 'DELE $1.mkv' u1 g1"; }

	samplerel test Sample.Release-GRP ""
	nfoind="$SITE/test/(no-nfo)-Sample.Release-GRP"; sfvind="$SITE/test/(no-sfv)-Sample.Release-GRP"
	ln -sfn "$s" "$nfoind"; ln -sfn "$s" "$sfvind"
	ln -s "$s" "$ind"; delsample x "one sample left"
	ok "[ ! -L '$ind' ]" "postdel removed a stale (no-sample) while a sample is left"
	ok "[ -L '$nfoind' ] && [ -L '$sfvind' ]" "postdel in Sample/ kept the release's (no-nfo) and (no-sfv)"
	rm -f "$ind"; delsample y "last sample"
	ok "[ -L '$ind' ] && [ '$ind' -ef '$s' ]" "postdel created (no-sample), pointing at the release"
	ok "ls '$s' | grep -q 'COMPLETE'" "the release itself is still complete"
	rm -f "$nfoind" "$sfvind"

	samplerel test Sample.CDs-GRP CD1
	delsample x "cd release"; delsample y "cd release, last sample"
	ok "[ -L '$ind' ] && [ '$ind' -ef '$s' ]" "postdel created (no-sample) for a release with its sfv in CD1"

	s=$(mkrel test Sample.Zip-GRP); ind="$SITE/test/(no-sample)-Sample.Zip-GRP"; rm -f "$ind"
	mkdir -p "$s/Sample"; : > "$s/part1.zip"; echo x > "$s/Sample/x.mkv"
	delsample x "zip release, last sample"
	ok "[ -L '$ind' ] && [ '$ind' -ef '$s' ]" "postdel created (no-sample) for a zip release"

	samplerel test Sample.Wiped-GRP ""
	rm "$s"/*.r01 "$s"/*.sfv; delsample x "release being wiped"; delsample y "release being wiped, last sample"
	ok "[ ! -L '$ind' ]" "no (no-sample) for a release without its sfv or zip"

	samplerel test Sample.DIRFIX-GRP ""
	delsample x "ignored release"; delsample y "ignored release, last sample"
	ok "[ ! -L '$ind' ]" "no (no-sample) for a release on the ignore list"

	samplerel incoming/games Sample.Elsewhere-GRP ""
	delsample x "unchecked section"; delsample y "unchecked section, last sample"
	ok "[ ! -L '$ind' ]" "no (no-sample) outside check_for_missing_sample_dirs"

	# a stale indicator goes in any section when the cd's parent has a sample
	samplerel incoming/games Sample.Stale-GRP CD1
	ln -s "$s" "$ind"; noasan "rescan runs in CD1" sh -c "cd '$s/CD1' && '$SBIN/rescan'"
	ok "[ ! -L '$ind' ]" "rescan removed a stale (no-sample)"
	ln -sfn "$s" "$ind"; noasan "postunnuke runs for CD1" sh -c "cd '$SITE/incoming/games' && '$SBIN/postunnuke' 'site unnuke Sample.Stale-GRP/CD1' u1 g1"
	ok "[ ! -L '$ind' ]" "postunnuke removed a stale (no-sample)"
	echo f2 > "$stage/f2.r02"; cp "$stage/f2.r02" "$s/CD1/"
	printf 'f1.r01 %s\r\nf2.r02 %s\r\n' "$(crc32hex "$stage/f1.r01")" "$(crc32hex "$stage/f2.r02")" > "$s/CD1/release.sfv"
	sh -c "cd '$s/CD1' && '$SBIN/rescan'" >/dev/null 2>&1
	ln -sfn "$s" "$ind"; rm "$s/CD1/f2.r02"; noasan "postdel handles a DELE in CD1" sh -c "cd '$s/CD1' && '$SBIN/postdel' 'DELE f2.r02' u1 g1"
	ok "[ ! -L '$ind' ]" "postdel removed a stale (no-sample) on a DELE in CD1"
fi
summary
