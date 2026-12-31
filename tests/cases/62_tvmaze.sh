#!/bin/bash
# TVMaze plugin: lookups against a canned reply (no network).
. "$TESTDIR/lib.sh"
command -v tclsh >/dev/null || { skip "tclsh not installed"; summary; exit 0; }

cat > "$WORK/tv.tcl" <<'EOF'
proc putlog {m} {}
proc bind args {}
package provide http 2.9
package provide tls 1.7
namespace eval ::tls {}
namespace eval ::http {
	variable open 0
	variable status ok
	variable reply {}
	proc config args {}
	proc register args {}
	proc quoteString {s} { return $s }
	proc geturl {url args} { variable open; incr open; return tok }
	proc status {t} { variable status; return $status }
	proc data {t} { variable reply; return $reply }
	proc cleanup {t} { variable open; incr open -1 }
}
namespace eval ::ngBot { variable postcommand; variable variables; variable disable; variable zeroconvert }
source [lindex $argv 0]
proc check {name cond {detail ""}} { if {$cond} { puts "PASS $name" } else { puts "FAIL $name ($detail)" } }
proc lookup {} { return [catch {array set ::info_ [::ngBot::plugin::TVMaze::GetShowAndEpisode Show 1 2]} ::err] }

set show {{"id":1,"name":"Show","url":"%s://www.tvmaze.com/shows/1","_embedded":{"previousepisode":{"name":"Old","season":1,"number":9,"airdate":"2026-01-01"},"nextepisode":{"name":"New","season":2,%s"airdate":"2026-02-01"}}}}
foreach scheme {http https} {
	set ::http::reply [format $show $scheme {"number":3,}]
	set rc [lookup]
	check "$scheme show and episode links come out as https" \
		[expr {$rc == 0 && $info_(show_url) eq "https://www.tvmaze.com/shows/1" && $info_(episode_url) eq $info_(show_url)}] $err
}
check "the next episode is formatted" [expr {$info_(show_next_episode) eq "S02E03"}]
set ::http::reply [format $show https ""]
check "a next episode without a number doesn't fail the lookup" [expr {[lookup] == 0}] $err

# 404 episode response falls back to show info cleanly instead of throwing on missing episode_url
set ::http::replies [list [format $show https {"number":3,}] {{"name":"Not Found","message":"","code":0,"status":404}}]
proc ::http::geturl {url args} {
	variable open; variable reply; variable replies
	incr open
	set reply [lindex $replies 0]
	set replies [lrange $replies 1 end]
	return tok
}
array unset ::info_
set rc404 [lookup]
check "a 404 episode falls back to show info without crashing" \
	[expr {$rc404 == 0 && $info_(show_name) eq "Show" && ![info exists info_(episode_url)]}] $err

# ptrigger replies to IRC nick (not Eggdrop handle '*') and pub passes nick to checkchan
set ::sent_tv {}; set ::checked_nick ""
proc ::ngBot::sndone {target msg} { lappend ::sent_tv [list $target $msg] }
proc ::ngBot::checkchan {nick chan} { set ::checked_nick $nick }
::ngBot::plugin::TVMaze::Trigger Alice u@h * ""
check "ptrigger replies to IRC nick instead of Eggdrop handle" \
	[expr {[lindex $::sent_tv 0 0] eq "Alice"}] "sent=$::sent_tv"
set ::sent_tv {}
::ngBot::plugin::TVMaze::Trigger Alice u@h * #main ""
check "pub trigger passes IRC nick to checkchan and replies to chan" \
	[expr {$::checked_nick eq "Alice" && [lindex $::sent_tv 0 0] eq "#main"}] "nick=$::checked_nick sent=$::sent_tv"

set ::http::status timeout
check "a timeout is reported" [expr {[lookup] == 1 && $err eq "Connection timeout"}] $err
check "every http reply is freed" [expr {$::http::open == 0}] "$::http::open left"
EOF
tclsh "$WORK/tv.tcl" "$TREE/sitebot/plugins/TVMaze.tcl" >"$WORK/tv.o" 2>&1
grep -q 'reply is freed' "$WORK/tv.o" || _no "TVMaze test script ran to the end" "$(tail -c300 "$WORK/tv.o")"
while read -r line; do case "$line" in PASS*) _ok "${line#PASS }";; FAIL*) _no "${line#FAIL }";; esac; done < "$WORK/tv.o"
summary
