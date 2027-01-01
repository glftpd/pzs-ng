#!/bin/bash
# Slow lane (SLOW=1): coverage-guided fuzzing of the uploader-controlled parsers with
# AFL++ under ASan.  Parsers are ftpd-mode-independent, so this runs once (under
# fluffer) and skips on the other modes.  Needs afl-fuzz + afl-clang-fast; skips if
# absent.  FUZZ_SECS (default 25) is the time per parser.
. "$TESTDIR/lib.sh"
[ -n "${SLOW:-}" ] || { skip "SLOW not set"; summary; exit 0; }
[ "$MODE" = fluffer ] || { skip "parsers are mode-independent; fuzzed under fluffer"; summary; exit 0; }
command -v afl-fuzz >/dev/null && command -v afl-clang-fast >/dev/null || { skip "AFL++ (afl-fuzz/afl-clang-fast) not installed"; summary; exit 0; }
SECS=${FUZZ_SECS:-25}

fz="$WORK/fuzz"; rm -rf "$fz"; mkdir -p "$fz/inc"; : > "$fz/inc/syslimits.h"   # clang lacks the header objects.h wants
src="$WORK/fluffer/zipscript/src"
CFL=$(sed -n 's/^CFLAGS=//p' "$src/Makefile")
LDF=$(sed -n 's/^LDFLAGS=//p' "$src/Makefile")
LBS=$(sed -n 's/^LIBS=//p' "$src/Makefile")
FLB=$(sed -n 's/^FLAC_LIBS=//p' "$src/Makefile")
# build an instrumented harness: harness + ZS sources compiled with afl-clang-fast + ASan
if ! ( cd "$src" && AFL_QUIET=1 afl-clang-fast -g -O1 -fsanitize=address,undefined -I"$fz/inc" $CFL \
	-Wno-error -o "$fz/h" "$TESTDIR/fixtures/h_fuzz.c" \
	zsfunctions.c convert.c race-file.c helpfunctions.c stats.c mp3info.c abs2rel.c crc.c \
	dizreader.c multimedia.c audiosort.c complete.c ../../lib/strl/strlcpy.o $LBS $FLB $LDF ) >"$fz/build.log" 2>&1; then
	_no "fuzz harness built" "$(grep -m1 -E 'error|undefined' "$fz/build.log")"; summary; exit 0
fi

seed(){ mkdir -p "$fz/in_$1"; printf "$2" > "$fz/in_$1/s0"; }
seed sfv    '; comment\r\nfile.r00 0123ABCD\nfile.rar DEADBEEF\n'
seed diz    'Some.Release [01/15]\r\n(xx/15)\n'
seed mp3    'ID3\003\000\000\000\000\000\000\377\373\220\144\000\000'
seed stats  'USER x\nDAYUP 1 2 3\nWKUP 1 2 3\n\n'
seed passwd 'glftpd:x:0:0:0:/site:/bin/false\nu:x:1:2::/s:/b\n'
seed avi    'RIFF\030\000\000\000AVI LIST\004\000\000\000movi'
printf '\032\105\337\243\201\000\030\123\200\147\377\026\124\256\153\210\256\206\203\201\001\340\201\000' > "$fz/in_avi/s1"
printf '\000\000\000\020ftypisom\000\000\002\000\000\000\000\010moov' > "$fz/in_avi/s2"
seed audio  'fLaC\200\000\000\042\020\000\020\000\000\000\000\000\000\000\012\304\102\360\000\006\272\200\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000'
printf 'OggS\000\002\000\000\000\000\000\000\000\000\001\000\000\000\000\000\000\000\000\000\000\000\001\023OpusHead\001\002\070\001\200\273\000\000\000\000\000' > "$fz/in_audio/s1"
printf 'OggS\000\002\000\000\000\000\000\000\000\000\002\000\000\000\000\000\000\000\000\000\000\000\001\036\001vorbis\000\000\000\000\002\104\254\000\000\000\000\000\000\000\356\002\000\000\000\000\000\270\001' > "$fz/in_audio/s2"
printf '\000\000\000\020ftypM4A \000\000\000\000\000\000\000\010moov' > "$fz/in_audio/s3"

for p in sfv diz mp3 audio stats passwd avi; do
	AFL_SKIP_CPUFREQ=1 AFL_I_DONT_CARE_ABOUT_MISSING_CRASHES=1 AFL_NO_UI=1 AFL_NO_AFFINITY=1 AFL_BENCH_UNTIL_CRASH=1 \
	ASAN_OPTIONS=abort_on_error=1:detect_leaks=0:symbolize=0 UBSAN_OPTIONS=halt_on_error=1:abort_on_error=1 \
		timeout $((SECS+20)) afl-fuzz -V "$SECS" -i "$fz/in_$p" -o "$fz/out_$p" -- "$fz/h" "$p" @@ >"$fz/afl_$p.log" 2>&1 || true
	nc=$(ls "$fz/out_$p/default/crashes" 2>/dev/null | grep -c '^id:' || true)
	nh=$(ls "$fz/out_$p/default/hangs"   2>/dev/null | grep -c '^id:' || true)
	ex=$(sed -n 's/^execs_done *: *//p' "$fz/out_$p/default/fuzzer_stats" 2>/dev/null)
	# "no crashes" only counts if AFL really ran the target
	ok "[ '${ex:-0}' -gt 0 ] && [ '${nc:-0}' = 0 ] && [ '${nh:-0}' = 0 ]" \
		"fuzz $p: ${SECS}s, ${ex:-0} execs, ${nc:-0} crashes, ${nh:-0} hangs"
done
rm -f "$USERFILES/fz"	# the stats harness writes its input there
summary
