#!/bin/bash
# DeluserBan + NickDb: a deleted user is kicked and banned by host, and whoever took the nick is left alone.
. "$TESTDIR/lib.sh"
command -v tclsh >/dev/null || { skip "tclsh not installed"; summary; exit 0; }
echo 'if {[catch {package require sqlite3}]} {exit 1}' > "$WORK/has.tcl"
tclsh "$WORK/has.tcl" || { skip "Tcl sqlite3 package not installed"; summary; exit 0; }

cat > "$WORK/db.tcl" <<'EOF'
package require sqlite3
proc load args {}
set ::binds {}; set ::out {}
array set ::on {}
proc putlog args {}
proc bind {type flags mask cmd} { lappend ::binds [list $type $cmd] }
proc unbind {type flags mask cmd} {
	set i [lsearch -exact $::binds [list $type $cmd]]
	if {$i == -1} { error "no such binding" }
	set ::binds [lreplace $::binds $i $i]
}
proc fire {type args} { foreach b $::binds { if {[lindex $b 0] eq $type} { [lindex $b 1] {*}$args } } }
proc putquick {t args} { lappend ::out $t }
proc putkick {chan nick reason} { lappend ::out "KICK $chan $nick" }
proc newchanban {chan mask by reason} { lappend ::out "BAN $chan $mask" }
proc channels {} { return {#main #staff} }
proc botisop c { return 1 }
proc botishalfop c { return 0 }
proc onchan {nick chan} { return [info exists ::on([string tolower $nick],$chan)] }
proc getchanhost {nick args} {
	foreach c [channels] { if {[onchan $nick $c]} { return $::on([string tolower $nick],$c) } }
	return ""
}
set ::botnick Bot
namespace eval ::ngBot { variable postcommand; variable precommand; proc rightscheck args { return 1 } }
foreach f {NickDb DeluserBan} { source [lindex $argv 0]/$f.tcl }
set nd ::ngBot::plugin::NickDb; set db ::ngBot::plugin::DeluserBan
set ${nd}::filePath ":memory:"
${nd}::init; ${db}::init
proc check {name cond} { puts "[expr {$cond ? "PASS" : "FAIL"}] $name[expr {$cond ? "" : " (out=$::out)"}]" }
proc enter {nick user args} {
	array unset ::on
	::ngBot::plugin::NickDb::InviteEvent INVITEUSER $nick $user g 3
	foreach c $args { set ::on([string tolower $nick],$c) "id@$user.vhost" }
}
proc delete {user} { set ::out {}; foreach s $::ngBot::precommand(DELUSER) { $s DELUSER x [list op $user] } }
proc has {what} { return [expr {[lsearch -exact $::out $what] != -1}] }

enter Boss boss #main #staff; delete boss
check "a deleted user is kicked from every channel" [expr {[has "KICK #main Boss"] && [has "KICK #staff Boss"]}]
check "the ban is on the host, not the nick" [has "BAN #main *!*@boss.vhost"]
check "the ban comes before the kick" \
	[expr {[lsearch -glob $::out BAN*] != -1 && [lsearch -glob $::out BAN*] < [lsearch -glob $::out KICK*]}]
set ${db}::banMask "*!%(ident)@%(host)"; delete boss
check "the ban mask can be changed" [has "BAN #main *!id@boss.vhost"]

enter Boss boss #main; fire sign Boss h * #main bye; set ::on(boss,#main) "x@innocent.host"; delete boss
check "after a quit, whoever took the nick is left alone" [expr {$::out eq ""}]
enter Boss boss #main #staff; fire part Boss h * #staff bye; unset ::on(boss,#staff); delete boss
check "leaving one of two channels doesn't forget the user" [has "KICK #main Boss"]
fire part Boss h * #main bye; delete boss
check "leaving the last channel does" [expr {$::out eq ""}]
enter Boss boss #main; fire kick op h * #main BOSS out; delete boss
check "so does being kicked from it" [expr {$::out eq ""}]
enter boss boss #main; fire nick Boss h * #main Boss2; array unset ::on; set ::on(boss2,#main) id@boss.vhost; delete boss
check "a nick change is followed whatever the case of the invite" [has "KICK #main Boss2"]
enter Boss boss; delete boss
check "without a known host nobody is banned" [expr {![string match "*BAN*" $::out]}]
${db}::deinit; ${nd}::deinit
check "deinit removes the binds" [expr {$::binds eq ""}]
EOF
tclsh "$WORK/db.tcl" "$TREE/sitebot/plugins" >"$WORK/db.o" 2>&1
grep -q 'deinit removes' "$WORK/db.o" || _no "DeluserBan test script ran to the end" "$(tail -c300 "$WORK/db.o")"
while read -r line; do case "$line" in PASS*) _ok "${line#PASS }";; FAIL*) _no "${line#FAIL }";; esac; done < "$WORK/db.o"
summary
