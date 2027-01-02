#!/bin/bash
# ngBot themereplace(): announce fields can't inject Tcl, and normal announces render.
. "$TESTDIR/lib.sh"
command -v tclsh >/dev/null || { skip "tclsh not installed"; summary; exit 0; }

cat > "$WORK/tr.tcl" <<'EOF'
# load themereplace from ngBot.tcl as shipped, then feed it hostile and normal text
set ::SECRET "bot-secret"
namespace eval ::ngBot { variable theme; array set theme {} }
set fh [open [lindex $argv 0]]; set data [read $fh]; close $fh
set i [string first "proc themereplace " $data]
set j [string first "\n\t}\n" $data $i]
namespace eval ::ngBot [string range $data $i [expr {$j + 2}]]
proc ::pwn {} { set ::pwned 1; return "" }
proc try {name text {want ""}} {
	set ::pwned 0
	if {[catch {set out [::ngBot::themereplace $text NONE]} err]} { set out "ERROR: $err" }
	set out [string map {\002 <b> \037 <u>} $out]
	if {$::pwned} { puts "FAIL $name: command executed"
	} elseif {[string match "ERROR:*" $out]} { puts "FAIL $name: $out"
	} elseif {$want ne "" && $out ne $want} { puts "FAIL $name: got {$out} want {$want}"
	} else { puts "PASS $name" }
}
try "quote in a %T{} field can't close the argument"  {%T{a"; ::pwn; "b}}
try "brackets in a field aren't run"                   {artist [::pwn] title}  {artist [::pwn] title}
try "brackets with ; inside %U{} aren't run"           {%U{[::pwn;]}}          {[::PWN;]}
try "variables in a field aren't expanded"             {leak $::SECRET here}   {leak $::SECRET here}
try "backslash in a field is kept"                     {AC\DC %T{ac\dc}}       {AC\DC Ac\dc}
try "case markers render"                              {%T{hello world} %U{up} %L{DOWN}} {Hello world UP down}
try "bold/underline render around a bracketed word"    {%b{new} [stats] %u{dir}} {<b>new<b> [stats] <u>dir<u>}
try "undefined color code renders text without crashing" {rel %c9{tag} end} {rel tag end}
EOF
tclsh "$WORK/tr.tcl" "$TREE/sitebot/ngBot.tcl" >"$WORK/tr.o" 2>&1
grep -q '^PASS\|^FAIL' "$WORK/tr.o" || _no "themereplace test script ran" "$(head -c200 "$WORK/tr.o")"
while read -r line; do case "$line" in PASS*) _ok "${line#PASS }";; FAIL*) _no "${line#FAIL }";; esac; done < "$WORK/tr.o"

# Blow.tcl DH1080 keyx: FiSH CBC, Mircryption _cbc, ECB policy, timeout recovery, nick change.
cat > "$WORK/mock_fish.sh" <<'EOF'
#!/bin/sh
case "$1" in
	DH1080gen)
		p10="PPPPPPPPPP"; p60="$p10$p10$p10$p10$p10$p10"
		b10="BBBBBBBBBB"; b60="$b10$b10$b10$b10$b10$b10"
		printf '%s %sA\n' "$p60$p60$p60" "$b60$b60$b60"
		;;
	DH1080comp)
		case "$3" in
			*FAILKEY*) exit 1 ;;
		esac
		printf 'SHAREDSECRET1234567890ABCDEFGHIJKLMNOPQRSTU\n'
		;;
	*) exit 1 ;;
esac
EOF
chmod +x "$WORK/mock_fish.sh"

cat > "$WORK/blow.tcl" <<'EOF'
set blow_path [lindex $argv 0]
set mock_fish [lindex $argv 1]

# Minimal Eggdrop stubs
set ::sent {}
set ::binds_reg {}
set ::timers {}
set ::timer_seq 0
set ::botnick "SiteBot"

proc putlog {msg} {}
proc putquick {text {opt ""}} { lappend ::sent [list quick $text] }
proc putserv  {text {opt ""}} { lappend ::sent [list serv $text] }
proc puthelp  {text {opt ""}} { lappend ::sent [list help $text] }
# In Eggdrop, putquick/putserv/puthelp are C commands (so `info args` errors on them).
rename info _orig_info
proc info {subcmd args} {
	if {$subcmd eq "args" && [lsearch -exact {putquick putserv puthelp} [lindex $args 0]] != -1} {
		error "\"[lindex $args 0]\" isn't a procedure"
	}
	uplevel 1 [list _orig_info $subcmd {*}$args]
}
proc bind {type flags mask procname} { lappend ::binds_reg [list $type $mask $procname] }
proc unbind {type flags mask procname} {}
proc binds {type} { return {} }
proc utimer {secs cmd} {
	incr ::timer_seq
	set id "timer$::timer_seq"
	dict set ::timers $id $cmd
	return $id
}
proc killutimer {id} {
	if {[dict exists $::timers $id]} { dict unset ::timers $id }
}
proc encrypt {key text} { return "ENC($key):$text" }
proc decrypt {key text} { return "DEC($key):$text" }

namespace eval ::ngBot {
	variable debugmode 0
	variable cmdpre "!"
	variable variables
	variable disable
	variable msgtypes
	variable precommand
	array set variables {}
	array set disable {}
	array set msgtypes {DEFAULT {}}
	array set precommand {}
	proc loadtheme {file args} {}
}

source $blow_path
set default_keyx $::ngBot::plugin::Blow::keyx
set ::ngBot::plugin::Blow::keyx true
set ::ngBot::plugin::Blow::blowso ""
set ::ngBot::plugin::Blow::fishpy $mock_fish
set ::ngBot::plugin::Blow::trustedUsers ""
set ::ngBot::plugin::Blow::topicUsers ""
set ::ngBot::plugin::Blow::keyxTimeout 60
::ngBot::plugin::Blow::init

set peer_pub "[string repeat A 180]A"
set bad_comp "[string repeat A 173]FAILKEYA"

proc reset_state {} {
	set ::sent {}
	set ::timers {}
	foreach arr {blowkey blowinit blowinit_cbc keyxstyle keyxqueue keyxtimer} {
		if {[array exists ::ngBot::plugin::Blow::$arr]} {
			foreach k [array names ::ngBot::plugin::Blow::$arr] {
				if {![string match "#*" $k]} {
					unset ::ngBot::plugin::Blow::${arr}($k)
				}
			}
		}
	}
	set ::ngBot::plugin::Blow::keyxCbc true
	set ::ngBot::plugin::Blow::keyxCbcForce true
	if {[info exists ::ngBot::plugin::Blow::keyxCbcStyle]} {
		set ::ngBot::plugin::Blow::keyxCbcStyle "fish"
	}
}

proc check {name cond {detail ""}} {
	if {$cond} { puts "PASS $name" } else { puts "FAIL $name ($detail)" }
}

# 0. Legacy DH1080 key exchange is disabled by default
check "Blow disables legacy DH1080 keyx by default" [expr {[string is false -strict $default_keyx]}] "default_keyx=$default_keyx"

# 1. Binds include both FiSH and Mircryption _cbc notices
set has_mirc_init [expr {[lsearch -exact $::binds_reg [list notc "DH1080_INIT_cbc *" ::ngBot::plugin::Blow::keyx_bind]] != -1}]
set has_mirc_fin  [expr {[lsearch -exact $::binds_reg [list notc "DH1080_FINISH_cbc *" ::ngBot::plugin::Blow::keyx_bind]] != -1}]
check "Blow registers Mircryption _cbc binds" [expr {$has_mirc_init && $has_mirc_fin}] "binds=$::binds_reg"

# 2. Client FiSH CBC INIT -> replies with FiSH CBC FINISH, stores cbc: key, encrypts PM in CBC
reset_state
::ngBot::plugin::Blow::keyx_bind Alice u@h * "DH1080_INIT $peer_pub CBC" SiteBot
set reply [lindex $::sent 0 1]
set key [::ngBot::plugin::Blow::getKey Alice]
set ::sent {}
putserv "PRIVMSG Alice :hello cbc"
set pm [lindex $::sent 0 1]
check "FiSH CBC INIT replies with CBC suffix and stores cbc: key" \
	[expr {[string match "NOTICE Alice :DH1080_FINISH * CBC" $reply] && [string match "cbc:*" $key]}] \
	"reply={$reply} key={$key}"
check "FiSH CBC PM encrypts with cbc: key" \
	[expr {[string match "PRIVMSG Alice :+OK ENC(cbc:*):hello cbc" $pm]}] "pm={$pm}"

# 3. Client Mircryption _cbc INIT -> replies with DH1080_FINISH_cbc (no trailing CBC), stores cbc: key
reset_state
::ngBot::plugin::Blow::keyx_bind Bob u@h * "DH1080_INIT_cbc $peer_pub" SiteBot
set reply [lindex $::sent 0 1]
set key [::ngBot::plugin::Blow::getKey Bob]
check "Mircryption _cbc INIT replies with DH1080_FINISH_cbc and stores cbc: key" \
	[expr {[string match "NOTICE Bob :DH1080_FINISH_cbc *" $reply] && ![string match "* CBC" $reply] && [string match "cbc:*" $key]}] \
	"reply={$reply} key={$key}"

# 4. Remembered Mircryption style used when bot later re-initiates keyx for Bob
catch {unset ::ngBot::plugin::Blow::blowkey(Bob)}
set ::sent {}
putserv "PRIVMSG Bob :invite me"
set init_msg [lindex $::sent 0 1]
check "Bot remembers Mircryption _cbc style on re-init" \
	[expr {[string match "NOTICE Bob :DH1080_INIT_cbc *" $init_msg]}] "init={$init_msg}"
set ::sent {}
::ngBot::plugin::Blow::keyx_bind Bob u@h * "DH1080_FINISH_cbc $peer_pub" SiteBot
set pm [lindex $::sent 0 1]
check "Mircryption _cbc FINISH flushes queued PM with cbc: key" \
	[expr {[string match "PRIVMSG Bob :+OK ENC(cbc:*):invite me" $pm]}] "pm={$pm}"

# 5. ECB INIT rejected when keyxCbcForce=true, accepted without cbc: when keyxCbcForce=false
reset_state
::ngBot::plugin::Blow::keyx_bind Carol u@h * "DH1080_INIT $peer_pub" SiteBot
check "ECB INIT rejected when keyxCbcForce is true" \
	[expr {[llength $::sent] == 0 && [::ngBot::plugin::Blow::getKey Carol] eq ""}] "sent=$::sent"

reset_state
set ::ngBot::plugin::Blow::keyxCbcForce false
::ngBot::plugin::Blow::keyx_bind Carol u@h * "DH1080_INIT $peer_pub" SiteBot
set reply [lindex $::sent 0 1]
set key [::ngBot::plugin::Blow::getKey Carol]
check "ECB INIT accepted without CBC suffix or cbc: prefix when keyxCbcForce is false" \
	[expr {[string match "NOTICE Carol :DH1080_FINISH *" $reply] && ![string match "* CBC" $reply] && $key ne "" && ![string match "cbc:*" $key]}] \
	"reply={$reply} key={$key}"

# 6. Bot CBC INIT + ECB FINISH: rejected & unstuck if forced; ECB fallback if not forced
reset_state
putserv "PRIVMSG Dave :secret1"
::ngBot::plugin::Blow::keyx_bind Dave u@h * "DH1080_FINISH $peer_pub" SiteBot
set stuck [expr {[info exists ::ngBot::plugin::Blow::blowinit(Dave)] || [info exists ::ngBot::plugin::Blow::blowinit(dave)]}]
check "ECB FINISH rejected without leaving nick stuck when keyxCbcForce is true" \
	[expr {!$stuck && [::ngBot::plugin::Blow::getKey Dave] eq ""}] "stuck=$stuck"

reset_state
set ::ngBot::plugin::Blow::keyxCbcForce false
putserv "PRIVMSG Dave :secret2"
set ::sent {}
::ngBot::plugin::Blow::keyx_bind Dave u@h * "DH1080_FINISH $peer_pub" SiteBot
set key [::ngBot::plugin::Blow::getKey Dave]
set pm [lindex $::sent 0 1]
check "ECB FINISH falls back to ECB (no cbc: prefix) when keyxCbcForce is false" \
	[expr {$key ne "" && ![string match "cbc:*" $key] && [string match "PRIVMSG Dave :+OK ENC(*):secret2" $pm] && ![string match "*ENC(cbc:*" $pm]}] \
	"key={$key} pm={$pm}"

# 7. Timeout clears blowinit so subsequent PMs re-initiate keyx (no permanent lockout)
reset_state
putserv "PRIVMSG Eve :first"
set t_ids [dict keys $::timers]
foreach tid $t_ids {
	set cmd [dict get $::timers $tid]
	eval $cmd
}
set stuck_after_to [expr {[info exists ::ngBot::plugin::Blow::blowinit(Eve)] || [info exists ::ngBot::plugin::Blow::blowinit(eve)]}]
set ::sent {}
putserv "PRIVMSG Eve :second"
set reinit [lindex $::sent 0 1]
check "Timeout clears blowinit and allows fresh keyx on next PM" \
	[expr {!$stuck_after_to && [string match "NOTICE Eve :DH1080_INIT * CBC" $reinit]}] \
	"stuck=$stuck_after_to reinit={$reinit}"

# 8. Incoming INIT supersedes stale in-flight blowinit instead of being ignored
reset_state
putserv "PRIVMSG Frank :pending"
set ::sent {}
::ngBot::plugin::Blow::keyx_bind Frank u@h * "DH1080_INIT_cbc $peer_pub" SiteBot
set reply [lindex $::sent 0 1]
set flushed [lindex $::sent 1 1]
check "Incoming INIT supersedes pending bot init and flushes queue" \
	[expr {[string match "NOTICE Frank :DH1080_FINISH_cbc *" $reply] && [string match "PRIVMSG Frank :+OK ENC(cbc:*):pending" $flushed]}] \
	"sent=$::sent"

# 9. Malformed / short key and DH1080comp failure do not send FINISH or throw
reset_state
set rc1 [catch {::ngBot::plugin::Blow::keyx_bind Mall u@h * "DH1080_INIT SHORTKEY CBC" SiteBot} err1]
set rc2 [catch {::ngBot::plugin::Blow::keyx_bind Mall u@h * "DH1080_INIT $bad_comp CBC" SiteBot} err2]
check "Short key and DH1080comp failure rejected before sending FINISH" \
	[expr {$rc1 == 0 && $rc2 == 0 && [llength $::sent] == 0 && [::ngBot::plugin::Blow::getKey Mall] eq ""}] \
	"rc1=$rc1 rc2=$rc2 sent=$::sent"

# 10. Nick change migrates blowkey, blowinit, keyxqueue, keyxstyle cleanly
reset_state
::ngBot::plugin::Blow::keyx_bind OldNick u@h * "DH1080_INIT_cbc $peer_pub" SiteBot
set rc_nick [catch {::ngBot::plugin::Blow::keyx_nick OldNick u@h * #chan NewNick} err_nick]
set moved_key [::ngBot::plugin::Blow::getKey NewNick]
set old_key [::ngBot::plugin::Blow::getKey OldNick]
check "Nick change migrates keyx state without Tcl errors" \
	[expr {$rc_nick == 0 && [string match "cbc:*" $moved_key] && $old_key eq ""}] \
	"rc=$rc_nick err=$err_nick moved={$moved_key} old={$old_key}"

# 11. Configurable default keyxCbcStyle "mircryption" for brand-new nicks
reset_state
if {[info exists ::ngBot::plugin::Blow::keyxCbcStyle]} {
	set ::ngBot::plugin::Blow::keyxCbcStyle "mircryption"
}
putserv "PRIVMSG Grace :hi mirc"
set init_mirc [lindex $::sent 0 1]
check "keyxCbcStyle mircryption initiates with DH1080_INIT_cbc" \
	[expr {[string match "NOTICE Grace :DH1080_INIT_cbc *" $init_mirc] && ![string match "* CBC" $init_mirc]}] \
	"init={$init_mirc}"

# 12. PM with cbc: key rejects non-CBC (+OK without *) when checkCbc=2
reset_state
set ::ngBot::plugin::Blow::checkCbc 2
::ngBot::plugin::Blow::keyx_bind Heidi u@h * "DH1080_INIT $peer_pub CBC" SiteBot
set ::sent {}
::ngBot::plugin::Blow::encryptedIncomingHandler Heidi u@h * "NOTCBCBLOCK"
set warn_pm [lindex $::sent 0 1]
check "PM with cbc: key warns on non-CBC ciphertext when checkCbc=2" \
	[expr {[string match "PRIVMSG Heidi :+OK ENC(cbc:*):*CBC*" $warn_pm]}] \
	"warn={$warn_pm}"

# 13. Case-insensitive nick matching (e.g. site invite lowercase vs MixedCase IRC nick)
reset_state
putserv "PRIVMSG mixednick :welcome"
set ::sent {}
::ngBot::plugin::Blow::keyx_bind MixedNick u@h * "DH1080_FINISH $peer_pub CBC" SiteBot
set key_ci [::ngBot::plugin::Blow::getKey mixednick]
set pm_ci [lindex $::sent 0 1]
check "Case-insensitive nick matches pending blowinit and flushes queued PM" \
	[expr {[string match "cbc:*" $key_ci] && [string match "PRIVMSG MixedNick :+OK ENC(cbc:*):welcome" $pm_ci]}] \
	"key={$key_ci} pm={$pm_ci}"

# 14. INVITE command is not dropped as BOGUS MESSAGE while keyx is in flight
reset_state
putserv "PRIVMSG Ivan :queued pm"
set ::sent {}
putquick "INVITE Ivan #chan1"
set inv_msg [lindex $::sent 0 1]
check "INVITE passes through unencrypted while keyx is in flight" \
	[expr {$inv_msg eq "INVITE Ivan #chan1"}] "sent=$::sent"

# 15. allowUnencrypted=false blocks cleartext to unconfigured channel
reset_state
set ::ngBot::plugin::Blow::allowUnencrypted false
set ::sent {}
putserv "PRIVMSG #unconfigured :top secret"
check "allowUnencrypted false blocks cleartext to unconfigured channel" \
	[expr {[llength $::sent] == 0}] "sent=$::sent"
set ::ngBot::plugin::Blow::allowUnencrypted true
putserv "PRIVMSG #unconfigured :public ok"
check "allowUnencrypted true allows cleartext to unconfigured channel" \
	[expr {[lindex $::sent 0 1] eq "PRIVMSG #unconfigured :public ok"}] "sent=$::sent"
set ::ngBot::plugin::Blow::allowUnencrypted false

# 16. keyxUsers enforced independently of trustedUsers, deleted users (flag 6) rejected
reset_state
set ::ngBot::location(USERS) "[file dirname $mock_fish]/blow_users"
file mkdir $::ngBot::location(USERS)
foreach {u f g} {opuser 13 STAFF reguser 3 USERS deluser 136 STAFF} {
	set fh [open "$::ngBot::location(USERS)/$u" w]
	puts $fh "FLAGS $f\nGROUP $g 0"
	close $fh
}
proc ::ngBot::plugin::Blow::GetFtpUser {nick} {
	switch -- $nick {
		OpNick  { return opuser }
		RegNick { return reguser }
		DelNick { return deluser }
		default { return "" }
	}
}
proc ::ngBot::rightscheck {rights user group flags} {
	if {$rights eq "=STAFF"} { return [expr {$group eq "STAFF"}] }
	if {$rights eq "1"} { return [expr {[string first "1" $flags] != -1}] }
	return 0
}
set ::ngBot::plugin::Blow::trustedUsers ""
set ::ngBot::plugin::Blow::keyxUsers "=STAFF"
::ngBot::plugin::Blow::keyx_bind RegNick u@h * "DH1080_INIT $peer_pub CBC" SiteBot
set reg_key [::ngBot::plugin::Blow::getKey RegNick]
::ngBot::plugin::Blow::keyx_bind DelNick u@h * "DH1080_INIT $peer_pub CBC" SiteBot
set del_key [::ngBot::plugin::Blow::getKey DelNick]
::ngBot::plugin::Blow::keyx_bind OpNick u@h * "DH1080_INIT $peer_pub CBC" SiteBot
set op_key [::ngBot::plugin::Blow::getKey OpNick]
check "keyxUsers enforces rights when trustedUsers is empty and rejects flag 6" \
	[expr {$reg_key eq "" && $del_key eq "" && [string match "cbc:*" $op_key]}] \
	"reg={$reg_key} del={$del_key} op={$op_key}"
# trustedUsers set with keyxUsers empty must not break keyx
reset_state
set ::ngBot::plugin::Blow::trustedUsers "1"
set ::ngBot::plugin::Blow::keyxUsers ""
::ngBot::plugin::Blow::keyx_bind RegNick u@h * "DH1080_INIT $peer_pub CBC" SiteBot
check "trustedUsers set with empty keyxUsers still allows keyx" \
	[expr {[string match "cbc:*" [::ngBot::plugin::Blow::getKey RegNick]]}]

# 17. unencryptedIncomingHandler enforces trustedUsers on unencrypted PMs and clears sender blowkey
reset_state
set ::ngBot::plugin::Blow::trustedUsers "1"
set ::ngBot::plugin::Blow::keyxUsers ""
set ::ngBot::plugin::Blow::allowUnencrypted false
set ::ngBot::plugin::Blow::keyxAllowUnencrypted true
::ngBot::plugin::Blow::keyx_bind OpNick u@h * "DH1080_INIT $peer_pub CBC" SiteBot
set rc_untrusted [::ngBot::plugin::Blow::unencryptedIncomingHandler "RegNick!u@h" PRIVMSG "SiteBot :!invite"]
set rc_trusted   [::ngBot::plugin::Blow::unencryptedIncomingHandler "OpNick!u@h" PRIVMSG "SiteBot :!invite"]
check "unencrypted PM rejects untrusted user and clears stale sender blowkey for trusted user" \
	[expr {$rc_untrusted == 1 && $rc_trusted == 0 && [::ngBot::plugin::Blow::getKey OpNick] eq ""}] \
	"untrusted=$rc_untrusted trusted=$rc_trusted key={[::ngBot::plugin::Blow::getKey OpNick]}"
set ::ngBot::plugin::Blow::trustedUsers ""

# 18. IrcTopic does not leak private channel topic to DEFAULT, GetTopic handles quotes/braces
reset_state
set ::ngBot::plugin::Blow::blowkey(#staff) "cbc:STAFFKEY"
proc topic {chan} { return {+OK CIPHERTEXT} }
set ::topic_one {}; set ::topic_all {}
proc ::ngBot::sndone {t m} { lappend ::topic_one [list $t $m] }
proc ::ngBot::sndall {e s m} { lappend ::topic_all [list $e $s $m] }
proc ::ngBot::ng_format {e s l} { return [lindex $l 0] }
::ngBot::plugin::Blow::IrcTopic OpNick u@h * #staff ""
check "IrcTopic replies to invoking channel instead of leaking to DEFAULT" \
	[expr {[lindex $::topic_one 0 0] eq "#staff" && [llength $::topic_all] == 0}] \
	"one=$::topic_one all=$::topic_all"
proc topic {chan} { return "unmatched \"quote and \{brace" }
set rc_gt [catch {::ngBot::plugin::Blow::GetTopic #staff} gt_out]
check "GetTopic handles unmatched quotes and braces without Tcl list error" \
	[expr {$rc_gt == 0 && $gt_out eq "unmatched \"quote and \{brace"}] "rc=$rc_gt out=$gt_out"

# 19. breakLine + put_bind split long messages cleanly in exact order
reset_state
set ::ngBot::plugin::Blow::blowkey(#long) "cbc:LONGKEY"
set ::ngBot::plugin::Blow::maxLength 20
set ::sent {}
set longmsg "alpha beta gamma delta epsilon zeta eta theta iota"
putserv "PRIVMSG #long :$longmsg"
set reassembled {}
foreach entry $::sent {
	if {[regexp {ENC\(cbc:LONGKEY\):(.*)$} [lindex $entry 1] -> part]} {
		lappend reassembled $part
	}
}
check "breakLine splits long messages in order without duplication or truncation" \
	[expr {[join $reassembled " "] eq $longmsg && [llength $reassembled] >= 3}] \
	"got={[join $reassembled { | }]}"
set ::ngBot::plugin::Blow::maxLength 305

# 20. deinit cleans up without errors
set rc_deinit [catch {::ngBot::plugin::Blow::deinit} err_deinit]
check "Blow deinit cleans up cleanly" [expr {$rc_deinit == 0}] "err=$err_deinit"
EOF
tclsh "$WORK/blow.tcl" "$TREE/sitebot/plugins/Blow.tcl" "$WORK/mock_fish.sh" >"$WORK/blow.o" 2>&1
grep -q '^PASS\|^FAIL' "$WORK/blow.o" || _no "Blow.tcl keyx test script ran" "$(head -c200 "$WORK/blow.o")"
while read -r line; do case "$line" in PASS*) _ok "${line#PASS }";; FAIL*) _no "${line#FAIL }";; esac; done < "$WORK/blow.o"

# readlog: text users control can't pose as another event, and one bad line can't take others down.
mkdir -p "$WORK/bot/users"
cp -r "$TREE/sitebot/modules" "$TREE/sitebot/themes" "$TREE/sitebot/ngBot.tcl" \
	"$TREE/sitebot/ngBot.conf.defaults" "$TREE/sitebot/ngBot.vars" "$WORK/bot/"
printf 'FLAGS 3\nTAGLINE hi\nGROUP users 0\n' > "$WORK/bot/users/bob"
printf 'FLAGS 3\nTAGLINE {oops\nGROUP users 0\n' > "$WORK/bot/users/brace"
printf 'FLAGS 13\nGROUP STAFF 0\n' > "$WORK/bot/users/boss"
printf 'FLAGS 136\nGROUP STAFF 0\n' > "$WORK/bot/users/gone"
printf '#!/bin/sh\n[ "$2" = pw ] && echo MATCH || echo NOMATCH\n' > "$WORK/bot/passchk"
chmod +x "$WORK/bot/passchk"
cat > "$WORK/bot/who" <<'EOF'
#!/bin/sh
echo '"USER" "1" "mallory" "g" "ID" "900" "bad"tag" "1h" "" "0%" "/site" "1"'
echo '"USER" "1" "carol" "g" "ID" "900" "tag" "1h" "" "0%" "/site" "2"'
EOF
chmod +x "$WORK/bot/who"
cat > "$WORK/bot/ngBot.conf" <<EOF
set ftpd_type glftpd
set use_glftpd2 YES
set mainchan "#main"
set sections "TEST"
set paths(TEST) "/site/x/*"
set chanlist(TEST) "#main"
set chanlist(DEFAULT) "#main"
set chanlist(WELCOME) ""
set invite_channels "#main"
set privchannel(#STAFF) "1"
set location(USERS) "$WORK/bot/users"
set binary(WHO) "$WORK/bot/who"
set binary(PASSCHK) "$WORK/bot/passchk"
set announce(THEMEFILE) "themes/default.zst"
set max_log_change 100000
EOF
cat > "$WORK/readlog.tcl" <<'EOF'
set dir [lindex $argv 0]
set ::version {1.8.4 1080400}
set ::uptime 0
set ::lastbind "!idle"
set ::sent {}
set ::logged {}
proc putlog {m} { lappend ::logged $m }
foreach p {putquick putserv puthelp} { proc $p {t args} { lappend ::sent $t } }
foreach p {bind unbind killutimer utimer binds} { proc $p args {} }
proc utimers {} { return "" }
proc rand {n} { return 0 }
foreach p {validchan botonchan botisop botishalfop} { proc $p {c} { return 1 } }
proc die args { puts "FAIL ngBot.tcl loads: [join $::logged { | }]"; exit 1 }
proc pwn args { set ::pwned 1; return 1 }
proc check {name cond} {
	if {$cond} { puts "PASS $name" } else { puts "FAIL $name (sent=$::sent log=[lrange $::logged 0 1])" }
}
source $dir/ngBot.tcl
::ngBot::init_version
::ngBot::init_theme
set date "Wed Dec 30 12:00:00 2026"
proc feed {type args} {
	set fh [open $::dir/log w]; puts $fh [join $args "\n"]; close $fh
	set ::sent {}; set ::logged {}; set ::pwned 0
	set ::ngBot::loglist [list $type 1 $::dir/log]
	set ::ngBot::lastread(1) 0
	::ngBot::readlogtimer
}
proc sent {pattern} { return [expr {[lsearch -glob $::sent $pattern] != -1}] }
set next "$date NEWDIR: \"/site/x/NextRel\" \"bob\" \"users\" \"t\""

feed 0 "$date INVITE: \"alice\" \"bob\" \"users\" \"3\" \"tag\""
check "a normal INVITE line still invites" [expr {[sent "INVITE alice #main"] && ![sent "INVITE alice #STAFF"]}]
feed 0 "$date NUKE: \"/site/x/rel\" \"nuker\" \"3\" \"reason\" \"bob 2048\""
check "a normal NUKE line is announced with its size" [sent "PRIVMSG #main :*bob*2.0*"]

feed 0 "$date NEWDIR: \"/site/x/rel\" \"bob\" \"users\" \"hey 1:1:1 2026 INVITE: evil bob g 1\""
check "a timestamp in a tagline can't fake an INVITE" [expr {![sent "INVITE *"] && [sent "PRIVMSG #main :*bob*"]}]
feed 0 "$date NEWDIR: \"/site/x/rel\" \"bob\" \"users\" \"hey 1:1:1 2026 NUKE: p n 1 r {u {\[pwn\]}} x\""
check "a timestamp in a tagline can't run a command" [expr {!$::pwned}]
feed 0 "$date NUKE: \"/site/x/rel\" \"nuker\" \"3\" \"reason\" {bob {\[pwn\]}}"
check "a nukee size isn't run as a command" [expr {!$::pwned}]
feed 1 "$date \[123     \] INVITE: evil bob g 1: id@host (2001:db8::1): Login failure. (user does not exist)"
check "a failed login can't fake an INVITE" [expr {![sent "INVITE *"]}]
feed 1 "$date \[123     \] INVITE: evil bob g 1"
check "login.log can't carry an INVITE" [expr {![sent "INVITE *"]}]
feed 1 "$date \[123     \] SETTOPIC: #main pwned"
check "login.log can't forge SETTOPIC" [expr {[llength $::sent] == 0}]
set rc [::ngBot::parselogin "DELUSER: 'op' deleted user 'bob'." ev data]
check "parselogin rejects forged DELUSER" [expr {!$rc}]
set rc [::ngBot::parselogin "LOGIN: id@host 1.2.3.4 bnc bob grp tag" ev data]
check "parselogin still accepts LOGIN" [expr {$rc && $ev eq "LOGIN"}]
set rc [::ngBot::parselogin "joe: id@host (2001:db8::1): Login failure. (wrong password)" ev data]
check "an IPv6 login failure is recognised" [expr {$rc && $ev eq "BADPASSWORD" && $data eq "joe id@host 2001:db8::1"}]
set rc [::ngBot::parselogin "joe: id@host (192.0.2.1): Login failure. (wrong password)" ev data]
check "an IPv4 login failure is recognised" [expr {$rc && $ev eq "BADPASSWORD" && $data eq "joe id@host 192.0.2.1"}]
set ::post_fired 0
proc ::test_post_inv args { incr ::post_fired }
lappend ::ngBot::postcommand(INVITEUSER) ::test_post_inv
feed 0 "$date INVITE: \"evil #STAFF\" \"bob\" \"users\" \"3\" \"tag\""
check "a nick with a space can't add a channel or fire postcommand" [expr {![sent "INVITE *"] && $::post_fired == 0}]
set ::ngBot::invite_channels_rights "!*"
feed 0 "$date INVITE: \"alice\" \"bob\" \"users\" \"3\" \"tag\""
check "unauthorized invite doesn't fire postcommand" [expr {![sent "INVITE *"] && $::post_fired == 0}]
set ::ngBot::invite_channels_rights "*"
set ::ngBot::postcommand(INVITEUSER) {}

# Disabled event still runs precommand (DeluserBan on DELUSER, Blow on SETTOPIC) without announcing
set ::pre_fired 0
proc ::test_pre_del {ev sec data} { incr ::pre_fired; return 1 }
lappend ::ngBot::precommand(DELUSER) ::test_pre_del
set ::ngBot::disable(DELUSER) 1
feed 2 "$date \[123     \] 'op' deleted user 'bob'."
check "disabled DELUSER still runs precommand without announcing" [expr {$::pre_fired == 1 && [llength $::sent] == 0}]
set ::ngBot::precommand(DELUSER) {}

# BADMSGINVITE honours redirect(BADMSGINVITE)
set ::ngBot::disable(BADMSGINVITE) 0
set ::ngBot::redirect(BADMSGINVITE) "#staff-alerts"
set ::sent {}; ::ngBot::module::glftpd::cmd_invite nick u@h * "boss wrongpw"
check "BADMSGINVITE honours redirect(BADMSGINVITE)" [sent "PRIVMSG #staff-alerts :*"]
unset ::ngBot::redirect(BADMSGINVITE)
set ::ngBot::disable(BADMSGINVITE) 1

# getoptions -max with leading zero cannot bypass maximum_results
set res 0; set oth ""
::ngBot::getoptions "-max 099999" res oth
check "getoptions caps leading-zero -max at maximum_results" [expr {$res == $::ngBot::maximum_results}]

# announcetochancheck matches configured prefixes when bindnopre is TRUE
set ::ngBot::cmdpre [list "!pn" "!"]
set ::ngBot::bindnopre "TRUE"
set ::ngBot::announcetochan(FREE) "YES"
check "announcetochancheck matches !pnfree with bindnopre TRUE" [expr {[::ngBot::announcetochancheck "!pnfree" "NO"] eq "YES"}]

# checkchan matches channels with glob metacharacters literally
set ::ngBot::disable(TRIGINALLCHAN) 1
set ::ngBot::mainchan "#\[site\]"
set ::cc_ok 0
proc ::run_cc {} { ::ngBot::checkchan nick "#\[site\]"; set ::cc_ok 1 }
::run_cc
check "checkchan matches literal bracketed channel name" [expr {$::cc_ok == 1}]
set ::ngBot::mainchan "#main"

# format_speed does not crash on empty string
set rc_fs [catch {::ngBot::format_speed "" TEST} fs_out]
check "format_speed handles empty speed without error" [expr {$rc_fs == 0 && $fs_out eq ""}]

# format_mb and *_size sibling cookies (auto MB/GB/TB, backwards-compatible *_mbytes)
set ::ngBot::sizemeasure "auto"
set ::ngBot::sizethreshold 1024
check "format_mb auto keeps <1024 MB in MB" [expr {[::ngBot::format_mb 512 TEST] eq "\002512.0\002MB"}]
check "format_mb auto promotes >=1024 MB to GB" [expr {[::ngBot::format_mb 51200 TEST] eq "\00250.00\002GB"}]
check "format_mb auto promotes >=1024*1024 MB to TB" [expr {[::ngBot::format_mb 1572864 TEST] eq "\0021.50\002TB"}]
check "format_mb passes non-numeric values unchanged" [expr {[::ngBot::format_mb "N/A" TEST] eq "N/A"}]
set ::ngBot::sizemeasure "gb"
check "format_mb gb forces GB unit" [expr {[::ngBot::format_mb 512 TEST] eq "\0020.50\002GB"}]
set ::ngBot::sizemeasure "disabled"
check "format_mb disabled returns raw value" [expr {[::ngBot::format_mb 51200 TEST] eq "51200"}]
set ::ngBot::sizemeasure "auto"

set ::ngBot::variables(TEST_SZ) "%pf %t_mbytes {%u_racer_name %u_racer_mbytes}"
set ::ngBot::announce(TEST_SZ) "%t_mbytesMB|%t_size|%loop1"
set ::ngBot::announce(TEST_SZ_LOOP1) "%u_racer_name:%u_racer_mbytesMB/%u_racer_size%splitter"
set sz_out [::ngBot::ng_format TEST_SZ TEST [list "/site/x/Rel" 51200 [list alice 2048 bob 512]]]
check "ng_format keeps *_mbytes raw and auto-scales *_size in body and %loop" \
	[expr {[string first "51200MB|\00250.00\002GB|alice:2048MB/\0022.00\002GB, bob:512MB/\002512.0\002MB" $sz_out] != -1}]

# An ngBot.vars edited to name the field *_size instead of *_mbytes still gets a unit
set ::ngBot::variables(TEST_SZ) "%pf %t_size {%u_racer_name %u_racer_size} %other_size"
set ::ngBot::announce(TEST_SZ) "%t_size|%loop1|%other_size"
set ::ngBot::announce(TEST_SZ_LOOP1) "%u_racer_name:%u_racer_size%splitter"
set sz_out [::ngBot::ng_format TEST_SZ TEST [list "/site/x/Rel" 1217 [list alice 2048 bob 512] 4096]]
check "ng_format scales *_size named directly in ngBot.vars, and no other *_size" \
	[expr {[string first "\0021.19\002GB|alice:\0022.00\002GB, bob:\002512.0\002MB|4096" $sz_out] != -1}]

# NUKEES %hsize auto-scales while legacy %size stays raw MB
set old_nukees $::ngBot::announce(NUKEES)
set ::ngBot::announce(NUKEES) "%u_name %size|%hsize"
set ::sent {}
feed 0 "$date NUKE: \"/site/x/BigNuke\" \"op\" \"3\" \"bad\" \"alice 2097152\""
set ::ngBot::announce(NUKEES) $old_nukees
check "NUKEES preserves raw %size and auto-scales %hsize" [sent "*alice 2048.0|\0022.00\002GB*"]

proc msginvite {argv} { set ::sent {}; set ::logged {}; ::ngBot::module::glftpd::cmd_invite nick u@h * $argv }
msginvite "boss pw"
check "!invite lets a siteop into a private channel" [expr {[sent "INVITE nick #main"] && [sent "INVITE nick #STAFF"]}]
msginvite "gone pw"
check "!invite refuses a deleted siteop everywhere" [expr {![sent "INVITE *"]}]
feed 0 "$date INVITE: \"nick\" \"gone\" \"STAFF\" \"136\" \"tag\""
check "SITE INVITE refuses a deleted siteop everywhere" [expr {![sent "INVITE *"]}]

feed 0 "$date INVITE: \"alice\" \"brace\" \"users\" \"3\" \"tag\"" $next
check "a brace in a user file's tagline doesn't stop the invite" [expr {[sent "INVITE alice #main"] && [sent "*NextRel*"]}]
feed 0 "$date NEWDIR: \"/site/x/a%c9{x}\" \"bob\" \"users\" \"t\"" $next
check "undefined color code in release name doesn't drop announce or next line" [expr {[llength $::sent] == 2 && [sent "*NextRel*"]}]
proc ::test_throw_once {ev sec data} { if {[string match "*BoomRel*" [lindex $data 0]]} { error "boom" }; return 1 }
lappend ::ngBot::precommand(NEWDIR) ::test_throw_once
feed 0 "$date NEWDIR: \"/site/x/BoomRel\" \"bob\" \"users\" \"t\"" $next
set ::ngBot::precommand(NEWDIR) {}
check "a failing line doesn't drop the next one" [sent "*NextRel*"]
feed 0 "$date NEWDIR: \"/site/x/a%l08{x}\" \"bob\" \"users\" \"t\"" $next
check "a padding width with a leading zero renders" [expr {[llength $::sent] == 2}]

set ::sent {}
catch {::ngBot::cmd_idlers nick u@h * #main ""}
check "a quote in a tagline doesn't break !idle for others" [sent "*carol*"]

# NickDb: names must come back as plain strings, not as list elements
set fh [open [lindex $argv 1]]; set data [read $fh]; close $fh
namespace eval ::nickdb {}
foreach p {GetIrcUser GetFtpUser} {
	set i [string first "    proc $p " $data]
	namespace eval ::nickdb [string range $data $i [expr {[string first "\n    \x7d" $data $i] + 5}]]
}
proc ::nickdb::db args { return [list {[foo]}] }
check "NickDb returns a bracketed nick unquoted" \
	[expr {[::nickdb::GetIrcUser x] eq {[foo]} && [::nickdb::GetFtpUser x] eq {[foo]}}]
EOF
tclsh "$WORK/readlog.tcl" "$WORK/bot" "$TREE/sitebot/plugins/NickDb.tcl" >"$WORK/readlog.o" 2>&1
grep -q 'NickDb returns' "$WORK/readlog.o" || _no "readlog test script ran to the end" "$(tail -c300 "$WORK/readlog.o")"
while read -r line; do case "$line" in PASS*) _ok "${line#PASS }";; FAIL*) _no "${line#FAIL }";; esac; done < "$WORK/readlog.o"
summary
