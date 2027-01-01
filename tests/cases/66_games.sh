#!/bin/bash
# Games plugin (Steam/RAWG): offline unit and integration checks with canned API replies.
. "$TESTDIR/lib.sh"
command -v tclsh >/dev/null || { skip "tclsh not installed"; summary; exit 0; }

cat > "$WORK/games_test.tcl" <<'EOF'
proc putlog {m} { lappend ::logged $m }
proc bind args { lappend ::bound $args }
package provide http 2.9
package provide tls 1.7
namespace eval ::tls {}
namespace eval ::http {
	variable open 0
	variable status ok
	variable ncode 200
	variable urls [list]
	variable replies [list]
	proc config args {}
	proc register args {}
	proc quoteString {s} { return [string map {" " "%20"} $s] }
	proc geturl {url args} {
		variable open; variable urls; variable replies; variable cur_reply
		incr open
		lappend urls $url
		set cur_reply [lindex $replies 0]
		set replies [lrange $replies 1 end]
		return tok
	}
	proc status {t} { variable status; return $status }
	proc ncode {t} { variable ncode; return $ncode }
	proc data {t} { variable cur_reply; return $cur_reply }
	proc cleanup {t} { variable open; incr open -1 }
}

namespace eval ::ngBot {
	variable postcommand
	variable variables
	variable disable
	variable zeroconvert
	set variables(NEWDIR) "%pf %u_name %g_name"
	set variables(PRE) "%pf %releasename %pregroup"
	proc loadtheme {file isplugin} { lappend ::themes $file }
	proc ng_format {event section data} { return [list $event $section $data] }
	proc sndall {event section msg} { lappend ::sent_all [list $event $section $msg] }
	proc sndone {target msg} { lappend ::sent_one [list $target $msg] }
	proc checkchan {nick chan} { set ::checked [list $nick $chan] }
}

source [lindex $argv 0]
::ngBot::plugin::Games::init

proc check {name cond {detail ""}} {
	if {$cond} { puts "PASS $name" } else { puts "FAIL $name ($detail)" }
}

# 1. Pure-Tcl JSON decoder
set d [::ngBot::plugin::Games::JsonDecode {{"a":"hi \"there\" \\ caf\u00e9","n":42.5,"b":true,"f":false,"z":null,"arr":[1,{"k":"v"}]}}]
check "JsonDecode parses strings, escapes, numbers, booleans, null, nested containers" [expr {
	[dict get $d a] eq "hi \"there\" \\ caf\u00e9" &&
	[dict get $d n] == 42.5 &&
	[dict get $d b] == 1 &&
	[dict get $d f] == 0 &&
	[dict get $d z] eq "" &&
	[dict get [lindex [dict get $d arr] 1] k] eq "v"
}]
set rc_deep [catch {::ngBot::plugin::Games::JsonDecode [string repeat "\[" 40][string repeat "\]" 40]} derr]
check "JsonDecode rejects excessive nesting depth" [expr {$rc_deep != 0}] $derr

# 2. Scene release name cleaning & platform detection
set c1 [::ngBot::plugin::Games::CleanReleaseName "Cyberpunk.2077.Update.v2.1.MULTI12-RUNE" true]
check "CleanReleaseName strips group, update, version, and MULTI tags" [expr {[lindex $c1 0] eq "Cyberpunk 2077" && [lindex $c1 1] eq ""}] $c1
set c2 [::ngBot::plugin::Games::CleanReleaseName "Super.Mario.Bros.Wonder.NSW-VENOM" true]
check "CleanReleaseName detects Nintendo Switch platform hint" [expr {[lindex $c2 0] eq "Super Mario Bros Wonder" && [lindex $c2 1] eq "switch"}] $c2
set c3 [::ngBot::plugin::Games::CleanReleaseName "God.of.War.Ragnarok.PS5-DUPLEX" true]
check "CleanReleaseName detects PS5 platform hint" [expr {[lindex $c3 0] eq "God of War Ragnarok" && [lindex $c3 1] eq "ps5"}] $c3
set c4 [::ngBot::plugin::Games::CleanReleaseName "Noble.Fates.Update.v1.0.4.9-GROUP" false]
check "CleanReleaseName cleans scene release names passed to !game trigger" [expr {[lindex $c4 0] eq "Noble Fates" && [lindex $c4 1] eq ""}] $c4
set c5 [::ngBot::plugin::Games::CleanReleaseName "Half-Life" false]
check "CleanReleaseName preserves normal hyphenated game titles in !game" [expr {[lindex $c5 0] eq "Half-Life"}] $c5

# 3. Steam Store API lookup (search + appdetails)
set steam_search {{"total":1,"items":[{"id":1091500,"name":"Cyberpunk 2077"}]}}
set steam_detail {{"1091500":{"success":true,"data":{"name":"Cyberpunk 2077","steam_appid":1091500,"is_free":false,"short_description":"<b>Open-world</b> RPG &amp; action.","developers":["CD PROJEKT RED"],"publishers":["CD PROJEKT RED"],"platforms":{"windows":true,"mac":false,"linux":true},"metacritic":{"score":86},"genres":[{"id":"3","description":"RPG"},{"id":"1","description":"Action"}],"release_date":{"date":"Dec 9, 2020"},"price_overview":{"final_formatted":"$59.99"}}}}}
set ::http::replies [list $steam_search $steam_detail]
set ::http::urls [list]
array set g [::ngBot::plugin::Games::LookupGame "Cyberpunk 2077"]
check "Steam lookup extracts title, source, url, platforms, genres, metacritic, price, and clean desc" [expr {
	$g(title) eq "Cyberpunk 2077" &&
	$g(source) eq "Steam" &&
	$g(url) eq "https://store.steampowered.com/app/1091500/" &&
	$g(platforms) eq "Windows / Linux" &&
	$g(genres) eq "RPG / Action" &&
	$g(developers) eq "CD PROJEKT RED" &&
	$g(metacritic) == 86 &&
	$g(price) eq "\$59.99" &&
	$g(description) eq "Open-world RPG & action."
}] [array get g]

# 4. In-memory TTL cache prevents duplicate HTTP calls
set ucount [llength $::http::urls]
array unset g
array set g [::ngBot::plugin::Games::LookupGame "Cyberpunk 2077"]
check "Cache serves repeated lookup with 0 extra HTTP requests" [expr {[llength $::http::urls] == $ucount && $g(title) eq "Cyberpunk 2077"}]

# 5. RAWG lookup with console platform filter (provider=auto, rawg_apikey set)
set ::ngBot::plugin::Games::games(rawg_apikey) "SUPERSECRETKEY"
set rawg_search {{"results":[{"id":58175,"name":"God of War Ragnarok"}]}}
set rawg_detail {{"id":58175,"slug":"god-of-war-ragnarok","name":"God of War Ragnarok","released":"2022-11-09","metacritic":94,"rating":4.72,"genres":[{"name":"Action"},{"name":"Adventure"}],"platforms":[{"platform":{"name":"PlayStation 5"}},{"platform":{"name":"PlayStation 4"}}],"developers":[{"name":"Santa Monica Studio"}],"publishers":[{"name":"Sony Interactive Entertainment"}],"esrb_rating":{"name":"Mature"},"description_raw":"Embark on a mythic journey."}}
set ::http::replies [list $rawg_search $rawg_detail]
set ::http::urls [list]
array unset g
array set g [::ngBot::plugin::Games::LookupGame "God of War Ragnarok" "ps5"]
check "Auto provider prioritizes RAWG with platform=187 for PS5 releases when key is set" [expr {
	$g(source) eq "RAWG" &&
	$g(title) eq "God of War Ragnarok" &&
	$g(url) eq "https://rawg.io/games/god-of-war-ragnarok" &&
	$g(metacritic) == 94 &&
	$g(rating) eq "4.7/5" &&
	$g(esrb) eq "Mature" &&
	[string first "platforms=187" [lindex $::http::urls 0]] != -1
}] [array get g]

# 6. Auto fallback: Steam returns empty -> falls back to RAWG; unrelated fuzzy hits rejected
set fb_search {{"results":[{"id":58175,"name":"Fallback Game"}]}}
set fb_desc_utf8 [encoding convertto utf-8 "Portugu\u00eas: Voc\u00ea \u00e9 um her\u00f3i."]
set fb_detail [string map [list __DESC__ $fb_desc_utf8] {{"id":58175,"slug":"fallback-game","name":"Fallback Game","released":"2022-11-09","metacritic":90,"rating":4.5,"genres":[{"name":"Action"}],"platforms":[{"platform":{"name":"PC"}}],"developers":[{"name":"Dev"}],"publishers":[{"name":"Pub"}],"esrb_rating":{"name":"Teen"},"description_raw":"__DESC__"}}]
set ::http::replies [list {{"total":0,"items":[]}} $fb_search $fb_detail]
array unset g
array set g [::ngBot::plugin::Games::LookupGame "Fallback Game"]
check "Auto provider falls back from Steam to RAWG and decodes UTF-8 JSON" [expr {
	$g(source) eq "RAWG" && $g(id) == 58175 &&
	$g(description) eq "Portugu\u00eas: Voc\u00ea \u00e9 um her\u00f3i."
}] [array get g]
set ::http::replies [list {{"total":0,"items":[]}} {{"results":[{"id":999,"name":"Experiment 9-0"}]}}]
set rc_bad [catch {::ngBot::plugin::Games::LookupGame "Noble Fates"} err_bad]
check "Unrelated fuzzy search hit (Experiment 9-0 for Noble Fates) is rejected" [expr {$rc_bad != 0}] $err_bad

# 7. LogEvent routes through ng_format + sndall (Blow.tcl compatible) & skips ignored subdirs
set ::sent_all [list]
::ngBot::plugin::Games::LogEvent "NEWDIR" "GAMES" [list "/site/incoming/games/Cyberpunk.2077-RUNE/Sample" "bob" "GRP"]
check "LogEvent skips ignored subdirs like Sample" [expr {[llength $::sent_all] == 0}]
::ngBot::plugin::Games::LogEvent "NEWDIR" "GAMES" [list "/site/incoming/games/Cyberpunk.2077-RUNE" "bob" "GRP"]
check "LogEvent announces matching section via sndall and ng_format" [expr {
	[llength $::sent_all] == 1 &&
	[lindex $::sent_all 0 0] eq "GAMES" &&
	[lindex $::sent_all 0 1] eq "GAMES" &&
	[lindex $::sent_all 0 2 2 3] eq "Cyberpunk 2077"
}] $::sent_all

# 8. Trigger: pub calls checkchan($nick, $chan) and replies to $chan; PM replies to $nick (not '*')
set ::sent_one [list]; set ::checked [list]
::ngBot::plugin::Games::Trigger Alice u@h * #main "Cyberpunk 2077"
check "pub trigger checks chan with nick and replies to channel" [expr {
	$::checked eq [list Alice #main] &&
	[lindex $::sent_one 0 0] eq "#main" &&
	[lindex $::sent_one 0 1 0] eq "GAMES-MSG"
}] $::sent_one
set ::sent_one [list]
::ngBot::plugin::Games::Trigger Alice u@h * ""
check "ptrigger replies to IRC nick instead of Eggdrop handle" [expr {[lindex $::sent_one 0 0] eq "Alice"}] $::sent_one

# 9. Error/timeout handling never leaks HTTP tokens or RAWG API key
set ::http::status timeout
set rc_to [catch {::ngBot::plugin::Games::LookupGame "Timeout Test"} err_to]
check "Timeout returns clean error without leaking RAWG API key" [expr {
	$rc_to != 0 && $err_to eq "Connection timeout" && [string first "SUPERSECRETKEY" $err_to] == -1
}] $err_to
set ::http::status ok
set ::http::ncode 404
set ::http::replies [list "" ""]
set rc_404 [catch {::ngBot::plugin::Games::LookupGame "NotFound Test"} err_404]
check "HTTP 404 returns clean error without leaking RAWG API key" [expr {
	$rc_404 != 0 && $err_404 eq "HTTP 404" && [string first "SUPERSECRETKEY" $err_404] == -1
}] $err_404
check "Every HTTP token is cleaned up (0 leaks)" [expr {$::http::open == 0}] "open=$::http::open"
EOF

tclsh "$WORK/games_test.tcl" "$TREE/sitebot/plugins/Games.tcl" >"$WORK/games.o" 2>&1
grep -q '0 leaks' "$WORK/games.o" || _no "Games test script ran to the end" "$(tail -c300 "$WORK/games.o")"
while read -r line; do
	case "$line" in
		PASS*) _ok "${line#PASS }";;
		FAIL*) _no "${line#FAIL }";;
	esac
done < "$WORK/games.o"
summary
