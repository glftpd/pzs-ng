#!/bin/bash
# psxc-imdb: text from IMDb and release names is data, never part of a sed command.
. "$TESTDIR/lib.sh"
P="$TREE/scripts/psxc-imdb"
cd "$WORK" || exit 1
EVIL='x^e;#%e;#/e;# & back\slash `tick`'

# the MYOWN loop as shipped, from the pair list to the end of the for loop
sed -n '/^ *MYOWNPAIRS=/,/^ *done$/p' "$P/main/psxc-imdb.sh" > loop.sh
grep -q 'MYOWNFORMAT1=' loop.sh || _no "MYOWN loop found in psxc-imdb.sh"
render() { ( . "$P/main/psxc-imdb-lib.sh"; NEWLINE="\\\\n"; BOLD="*"; MYOWNEMPTY="NA"; MYOWNFORMAT="$1"
	TITLENAME="$2" PLOTCLEAN="$3"; . ./loop.sh; printf '%s' "$MYOWNFORMAT1" ) 2>&1; }
want() { if [ "$2" = "$3" ]; then _ok "$1"; else _no "$1" "got {$2} want {$3}"; fi; }

want "a normal title and plot render" "$(render '%bold%imdbname%bold%newline%imdbplot (%imdbvotes)' 'Tom & Jerry' 'A cat.')" '*Tom & Jerry*\nA cat. (NA)'
want "sed characters in IMDb text are kept" "$(render '%imdbname|%imdbplot' "$EVIL" 'a ^ b')" "$EVIL|a ^ b"
render 'echo %imdbname' 'x >pwned^e;#' p >/dev/null
[ ! -e pwned ] && _ok "IMDb text isn't run as a command" || _no "IMDb text isn't run as a command"

# the nuker's warning message
grep 'NUKE_WARN_MSG=.*s%RELNAME' "$P/addons/psxc-imdb-nuker.sh" > warn.sh
out=$( ( . "$P/main/psxc-imdb-lib.sh"; NUKE_WARN_MSG='RELNAME: REASON (MOVIENAME)'; IMDBDIRNAME='Rel-GRP'
	NUKE_REASON="100% bad"; IMDBNAME="$EVIL"; BOLD=; . ./warn.sh; printf '%s' "$NUKE_WARN_MSG" ) 2>&1 )
want "the nuke warning keeps sed characters" "$out" "Rel-GRP: 100% bad ($EVIL)"

# symlink-maker cleanup
sed -n '/^proc_cleanup() {/,/^}/p;/^proc_cleanup_single() {/,/^}/p' "$P/addons/psxc-symlink-maker.sh" > clean.sh
mkdir -p Genre/Action rel; echo keep > Genre/Action/file; ln -s ../../gone Genre/Action/Dead; ln -s ../../gone Genre/Action/-Dead; ln -s ../../rel Genre/Action/Live
( . ./clean.sh; proc_cleanup_single "$WORK/Genre/" ) 2>/dev/null
[ ! -L Genre/Action/Dead ] && [ ! -L Genre/Action/-Dead ] && [ -L Genre/Action/Live ] && _ok "cleanup removes dead links only" || _no "cleanup removes dead links only"
[ -f Genre/Action/file ] && _ok "cleanup keeps a regular file" || _no "cleanup keeps a regular file"

# an nfo whose name starts with - is a file, not options for grep
mkdir -p dash; echo 'https://www.imdb.com/title/tt0133093/' > dash/-evil.nfo
sed -n '/^ FILENAME="\$RECVDARGS"/,/^   RESCAN=/p' "$P/main/psxc-imdb.sh" | sed '$d' > fname.sh
url=$( cd dash && . "$P/main/psxc-imdb-lib.sh" && RECVDARGS=-evil.nfo && . ../fname.sh && extract_imdb_url "$FILENAME" 1 </dev/null 2>&1 )
want "the url is read from an nfo starting with -" "$url" "https://www.imdb.com/title/tt0133093"

# the redirect page of a release dir starting with -
mkdir -p ./-Rel; grep '^ *DOTURLF=.*(basename' "$P/main/psxc-imdb.sh" > url.sh
( cd ./-Rel && . ../url.sh && echo x > $DOTURLF && chmod 666 $DOTURLF ) 2>/dev/null
[ "$(stat -c %a ./-Rel/-Rel 2>/dev/null)" = 666 ] && _ok "the redirect page works in a dir starting with -" || _no "the redirect page works in a dir starting with -"

# cleaner.sh removes dead links whose name or dir starts with -
mkdir -p cl/-dir; ln -s /nonexistent/x cl/-dead; ln -s /nonexistent/x cl/-dir/-dead2; echo keep > cl/-dir/-file
( cd cl && bash "$TREE/scripts/cleaner/cleaner.sh" ) >/dev/null 2>&1
[ ! -L cl/-dead ] && [ ! -L cl/-dir/-dead2 ] && [ -f cl/-dir/-file ] && _ok "cleaner handles names starting with -" || _no "cleaner handles names starting with -"

# psxc-imdb.tcl: IRC nick '|' cannot inject a Tcl exec pipeline in SearchDcc
if command -v tclsh >/dev/null 2>&1; then
	cat > "$WORK/mock_find.sh" <<'EOF'
#!/bin/sh
printf 'ARG1=[%s] ARG2=[%s]\n' "$1" "$2"
EOF
	chmod +x "$WORK/mock_find.sh"
	cat > "$WORK/psxc_tcl.tcl" <<'EOF'
set ::sent {}
proc bind args {}
proc putlog args {}
proc putserv {s} { lappend ::sent $s }
namespace eval ::ngBot { variable precommand; variable postcommand; variable variables; variable disable; variable redirect; variable msgtypes; array set msgtypes {DEFAULT {}} }
source [lindex $argv 0]
set ::ngBot::plugin::psxc-IMDb::psxc(FINDSCRIPT) [lindex $argv 1]
::ngBot::plugin::psxc-IMDb::SearchDcc "|" u@h * "id"
set out0 [lindex $::sent 0]
if {[string first "uid=" $out0] != -1} {
	puts "FAIL nick '|' executed 'id' via Tcl exec: $out0"
} elseif {[string first "ARG1=\[ |\] ARG2=\[id\]" $out0] != -1} {
	puts "PASS nick '|' is neutralized in psxc-imdb.tcl SearchDcc"
} else {
	puts "FAIL unexpected SearchDcc output: $::sent"
}
EOF
	WORK="$WORK" tclsh "$WORK/psxc_tcl.tcl" "$P/main/psxc-imdb.tcl" "$WORK/mock_find.sh" >"$WORK/psxc_tcl.o" 2>&1
	grep -q '^PASS\|^FAIL' "$WORK/psxc_tcl.o" || _no "psxc-imdb.tcl SearchDcc test ran" "$(head -c200 "$WORK/psxc_tcl.o")"
	while read -r line; do case "$line" in PASS*) _ok "${line#PASS }";; FAIL*) _no "${line#FAIL }";; esac; done < "$WORK/psxc_tcl.o"
fi

# psxc-imdb.sh: second instance exiting on held lock must not delete live lock, nor fall through on empty PID
sed -n '/^ *LOCKDIR="/,/^ *echo \$\$ > "\$IMDBPID"/p' "$P/main/psxc-imdb.sh" > lock_snip.sh
mkdir -p lkt; : > lkt/imdb.pid; mkdir lkt/imdb.pid.lock
( . "$P/main/psxc-imdb-lib.sh"; IMDBPID="$WORK/lkt/imdb.pid"; trap imdb_run_cleanup EXIT; . "$WORK/lock_snip.sh"; echo FELL_THROUGH > "$WORK/lkt/bad" ) 2>/dev/null
[ -d lkt/imdb.pid.lock ] && [ ! -e lkt/bad ] && _ok "psxc-imdb lock keeps live lock and does not fall through on empty PID" || _no "psxc-imdb lock keeps live lock and does not fall through on empty PID"

# psxc-imdb.sh: queue dequeue removes exact line, not prefix-matching releases
printf '/site/Rel\n/site/Rel.CD2\n' > qlog
grep '^ *grep -F ' "$P/main/psxc-imdb.sh" | head -n1 > dq.sh
( IMDBLINE='/site/Rel'; IMDBLOG="$WORK/qlog"; TMPFILE="$WORK/qtmp"; . "$WORK/dq.sh"; cat "$TMPFILE" > "$IMDBLOG" ) 2>/dev/null
want "queue dequeue keeps /site/Rel.CD2 when removing /site/Rel" "$(cat qlog)" "/site/Rel.CD2"

# psxc-imdb-nuker.sh: NUKE_LOGFILE is not created chmod 777 and NUKE_SAFEGUARD=1 protects missing score
grep -q 'chmod 600 "\$NUKE_LOGFILE"' "$P/addons/psxc-imdb-nuker.sh" && _ok "psxc-imdb-nuker creates NUKE_LOGFILE with mode 600" || _no "psxc-imdb-nuker creates NUKE_LOGFILE with mode 600"
sed -n '/^ *if \[ -z "`echo "\$IMDBSCORE"/,/^ *if \[ -z "\$NUKE_COMBO"/p' "$P/addons/psxc-imdb-nuker.sh" | sed '$d' > sg.sh
sg_out=$( ( NUKE_SAFEGUARD=1; IMDBSCORE=""; IMDBVOTES=""; IMDBNUMSCREENS=""; IMDBYEAR="2026"; . "$WORK/sg.sh"; printf '%s:%s' "$IMDBSCORE" "$IMDBVOTES" ) 2>/dev/null )
want "NUKE_SAFEGUARD=1 assigns safe defaults on missing score/votes" "$sg_out" "10:9999999"

# libcopy.sh: FreeBSD 14.2-RELEASE detected as freebsd5, 4.11-RELEASE as freebsd4
sed -n '/^case \$(uname -s) in/,/^esac/p' "$TREE/scripts/libcopy/libcopy.sh" > osdetect.sh
fbs14=$( ( uname() { [ "$1" = -s ] && echo FreeBSD || echo 14.2-RELEASE; }; . "$WORK/osdetect.sh"; printf '%s' "$os" ) )
fbs4=$(  ( uname() { [ "$1" = -s ] && echo FreeBSD || echo 4.11-RELEASE; }; . "$WORK/osdetect.sh"; printf '%s' "$os" ) )
want "libcopy detects FreeBSD 14.2 as freebsd5 and 4.11 as freebsd4" "$fbs14:$fbs4" "freebsd5:freebsd4"

# pre_check.tcl: files(exempt) exits 0, uppercase .SFV matched, dirs with [...] and spaces work
if command -v tclsh >/dev/null 2>&1; then
	pc="$WORK/pre_check_test.tcl"
	sed 's/^set files(exempt) ""/set files(exempt) "*.exempt"/' "$TREE/scripts/precheck/pre_check.tcl" > "$pc"
	pcd="$WORK/Rel.[2026] with space"
	mkdir -p "$pcd"
	printf 'track01.mp3 12345678\r\n' > "$pcd/ALBUM.SFV"
	tclsh "$pc" "ok.exempt" "$pcd" >/dev/null 2>&1; rc_ex=$?
	tclsh "$pc" "track01.mp3" "$pcd" >/dev/null 2>&1; rc_ok=$?
	tclsh "$pc" "notlisted.mp3" "$pcd" >/dev/null 2>&1; rc_no=$?
	tclsh "$pc" "SECOND.SFV" "$pcd" >/dev/null 2>&1; rc_dup=$?
	ok "[ $rc_ex -eq 0 ] && [ $rc_ok -eq 0 ] && [ $rc_no -eq 2 ] && [ $rc_dup -eq 2 ]" \
		"pre_check.tcl handles files(exempt), uppercase .SFV, and bracketed/spaced dirs"
fi
summary
