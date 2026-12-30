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

# 15. deinit cleans up without errors
set rc_deinit [catch {::ngBot::plugin::Blow::deinit} err_deinit]
check "Blow deinit cleans up cleanly" [expr {$rc_deinit == 0}] "err=$err_deinit"
EOF
tclsh "$WORK/blow.tcl" "$TREE/sitebot/plugins/Blow.tcl" "$WORK/mock_fish.sh" >"$WORK/blow.o" 2>&1
grep -q '^PASS\|^FAIL' "$WORK/blow.o" || _no "Blow.tcl keyx test script ran" "$(head -c200 "$WORK/blow.o")"
while read -r line; do case "$line" in PASS*) _ok "${line#PASS }";; FAIL*) _no "${line#FAIL }";; esac; done < "$WORK/blow.o"
summary
