#!/bin/bash
# AutoIRCFlag: flags go to whoever was just invited, whatever their host, not to whoever holds the nick.
. "$TESTDIR/lib.sh"
command -v tclsh >/dev/null || { skip "tclsh not installed"; summary; exit 0; }

mkdir -p "$WORK/users"
printf 'FLAGS 13\nGROUP STAFF 0\n' > "$WORK/users/boss"
printf 'FLAGS 3\nGROUP users 0\n' > "$WORK/users/joe"
printf 'FLAGS 136\nGROUP STAFF 0\n' > "$WORK/users/gone"
cat > "$WORK/af.tcl" <<'EOF'
set ::binds {}; set ::modes {}; set ::now 1000
proc putlog args {}
proc bind {type flags mask cmd} { lappend ::binds [list $type $cmd] }
proc unbind {type flags mask cmd} {
	set i [lsearch -exact $::binds [list $type $cmd]]
	if {$i == -1} { error "no such binding" }
	set ::binds [lreplace $::binds $i $i]
}
proc fire {type args} { foreach b $::binds { if {[lindex $b 0] eq $type} { [lindex $b 1] {*}$args } } }
proc pushmode {chan mode nick} { lappend ::modes "$mode $nick" }
rename clock _clock
proc clock {sub args} { if {$sub eq "seconds"} { return $::now }; uplevel 1 [list _clock $sub {*}$args] }
namespace eval ::ngBot {
	variable location; variable postcommand
	variable ns ::ngBot; variable np ::ngBot; variable privchannel
}
# the permission check as shipped
set fh [open [lindex $argv 2]]; set data [string map {\r ""} [read $fh]]; close $fh
foreach p {flagcheck rightscheck} {
	set i [string first "\tproc $p " $data]
	namespace eval ::ngBot [string range $data $i [expr {[string first "\n\t\x7d" $data $i] + 2}]]
}
set ::ngBot::location(USERS) [lindex $argv 1]
namespace eval ::ngBot::plugin::NickDb {
	namespace export GetFtpUser
	proc GetFtpUser {nick} { return [expr {[string equal -nocase $nick "Boss"] ? "boss" : ""}] }
}
source [lindex $argv 0]
set af ::ngBot::plugin::AutoIRCFlag
proc check {name cond} { puts "[expr {$cond ? "PASS" : "FAIL"}] $name[expr {$cond ? "" : " (modes=$::modes)"}]" }
proc invite {nick user} {
	if {![info exists ::ngBot::postcommand(INVITEUSER)]} { return }
	foreach s $::ngBot::postcommand(INVITEUSER) { $s INVITEUSER $nick $user g 3 }
}
proc join_ {nick host} { set ::modes {}; fire join $nick $host * #main; return $::modes }
proc fresh {} { incr ::now 100000 }
${af}::init

check "a known nick that joins without an invite gets nothing" [expr {[join_ Boss evil@evil.example] eq ""}]
fresh; invite Boss boss
check "an invited siteop gets op, whatever the host" [expr {[lsearch -exact [join_ boss x@some.vhost] "+o boss"] != -1}]
check "a second channel with a new vhost still works" [expr {[lsearch -exact [join_ Boss y@other.vhost] "+o Boss"] != -1}]
incr ::now 121
check "the invite runs out" [expr {[join_ Boss x@some.vhost] eq ""}]
fresh; invite joe joe
check "an invited normal user gets voice only" [expr {[join_ joe u@h] eq {{+v joe}}}]
fresh; invite Gone gone
check "a deleted siteop gets nothing" [expr {[join_ Gone u@h] eq ""}]
fresh; invite Boss boss; fire nick Boss u@h * #a Boss2; fire nick Boss u@h * #b Boss2
check "the invite follows a nick change" [expr {[lsearch -exact [join_ Boss2 u@h] "+o Boss2"] != -1}]
check "whoever takes the old nick gets nothing" [expr {[join_ Boss evil@h] eq ""}]
fresh; invite Boss boss; fire sign Boss u@h * #main bye
check "quitting ends the invite" [expr {[join_ Boss evil@h] eq ""}]
fresh; invite {we[ird} boss
check "a nick with a bracket works" [expr {[lsearch -exact [join_ {we[ird} u@h] "+o we\[ird"] != -1}]
fresh; invite old joe; fresh; invite new joe
check "old invites are dropped" [expr {[array names ${af}::invited] eq "new"}]
catch {set ${af}::inviteTime 0}
check "inviteTime 0 keeps the old behaviour" [expr {[lsearch -exact [join_ Boss any@h] "+o Boss"] != -1}]
${af}::deinit
check "deinit removes the binds and the event handler" \
	[expr {$::binds eq "" && [info exists ::ngBot::postcommand(INVITEUSER)] && $::ngBot::postcommand(INVITEUSER) eq ""}]
EOF
tclsh "$WORK/af.tcl" "$TREE/sitebot/plugins/AutoIRCFlag.tcl" "$WORK/users" "$TREE/sitebot/modules/glftpd.tcl" >"$WORK/af.o" 2>&1
grep -q 'deinit removes' "$WORK/af.o" || _no "AutoIRCFlag test script ran to the end" "$(tail -c300 "$WORK/af.o")"
while read -r line; do case "$line" in PASS*) _ok "${line#PASS }";; FAIL*) _no "${line#FAIL }";; esac; done < "$WORK/af.o"
summary
