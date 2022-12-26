################################################################################
# ngBot - Blow plugin v0.3 original concept by poci                            #
################################################################################
# These peeps have my thanks: comp :) neoxed, meij, god-emper, al gore and jesus
#
# FEATURES:
#
# - split lines if they become too long
# - enable/disable key exchange, or just allow it for a selected group of people
# - prevent the bot from sending unencrypted PRIVMSG/NOTICE.
# - set/read topic from irc (!topic) or from site ('site topic #chan topic')
# - integrates perfectly with pzs-ng and NickDb
# - CBC support (chan ofc and keyx), needs eggdrop 1.8.2+
# - more alternatives besides FiSH DH1080_tcl: FiSH-irssi or weechat-fish plugin
#
# INSTALLATION:
#
# 1. Edit the plugin theme (Blow.zpt) for the *TOPIC announces.
# 
# 2. Add the following to your glftpd.conf:
#      site_cmd        TOPIC           EXEC            /bin/ng-topic.sh
#      custom-topic 1 =siteops !*
#
# 3. Config the variables below (enable a DH plugin for keyx)
#
################################################################################

namespace eval ::ngBot::plugin::Blow {
	variable ns [namespace current]
	variable np [namespace qualifiers [namespace parent]]

	## Config Settings #####################################################
	variable blowkey
	##
	## Set the blowfish keys for each channel here. You can have as many
	## targets as you want. Add 'cbc:' prefix in front of blowkey to
	## enable CBC Mode. (Recommended)
	set blowkey(#chan1) "mYkeY1"
	set blowkey(#chan2) "MyKey2"
	set blowkey(#chan3) "cbc:myk3y"
	##
	## Use the blowfish key of the channel listed in mainChan for unknown
	## targets. Doesn't work when key exchanged is enabled. Case sensetive.
	## (Set to "" to disable)
	##    Example: variable mainChan "#chan1"
	variable mainChan "#chan1"
	##
	## Max character length unencrypted. 305 is a safe bet for both
	## UnrealIrcd and Hybrid (EFnet).
	variable maxLength 305
	##
	## Split at this character. You probably want to split at spaces.
	variable splitChar " "
	##
	## Respond to unencrypted messages. (1/true or 0/false)
	## This includes CTCP and also DCC. This means you will not
	## be able to get on the partyline via IRC.
	## Set this to false if you dont want to deal with them. (Recommended)
	variable allowUnencrypted false
	##
	## Allow DCC CHAT, even if allowUnencrypted is false
	variable allowDCC false
	##
	## Check for any EBC encrypted messages send in channel and pm
	## (1=Ignore 2=Msg 3=Kick 4=Ban or 0=Disable)
	variable checkCbc 2
	variable checkCbcMsg "Please use Blowfish with CBC Mode encryption."
	##
	## Key Exchange Settings ###############################################
	##
	## Note: All keys are stored in memory and are forgotten on
	##       rehash/reset/etc.
	##
	## Enable legacy FiSH DH1080 key exchange. (1/true or 0/false)
	## Disabled by default: FiSH DH1080 uses a fixed 1080-bit group that is weak
	## against modern attacks. Prefer pre-shared cbc: keys via blowkey/mainChan,
	## and enable keyx (ideally restricted via keyxUsers) only if you need
	## compatibility with legacy FiSH clients.
	variable keyx false
	##
	## Restrict which users are allowed to key exchange with the bot.
	## (Set to "" to disable)
	##    Example: variable keyxUsers "=siteops"
	variable keyxUsers ""
	##
	## Respond to unencrypted private messages and initiate a key exchange
	## before replying. The data sent back will be encrypted.
	## (1/true or 0/false)
	variable keyxAllowUnencrypted true
	##
	## Time to wait in seconds for a client to complete a key exchange
	## handshake. Some older version of FiSH for mIRC can take upwards of
	## 60 seconds to reply.
	variable keyxTimeout 120
	##
	## Enable default CBC key exchange (1/true or 0/false)
	variable keyxCbc true
	##
	## Abort keyx when receiving ECB keys (1/true or 0/false)
	## Note: If set to false, you might want to set checkCbc to 0 or 1
	variable keyxCbcForce true
	##
	## Default CBC key exchange syntax when the bot initiates keyx:
	##   "fish"        -> DH1080_INIT <pubkey> CBC (FiSH_10, FiSH-irssi, WeeChat)
	##   "mircryption" -> DH1080_INIT_cbc <pubkey> (Mircryption)
	## Incoming keyx requests in either syntax are always answered in matching syntax,
	## and a nick's last negotiated CBC syntax is remembered for future bot-initiated keyx.
	variable keyxCbcStyle "fish"
	##
	## Enabling ONE of these 3 methods is REQUIRED for DH key exchange to work
	## Set either blowso or fishpy. Using method 2 or 3 is recommended.
	##
	## 1. Original "FiSH-DH1080", set blowso "pzs-ng/plugins/DH1080_tcl.so"
	##    (and fishpy variable to ""). Get DH1080-source.zip and compile the .so
	##    yourself if you're a paranoid geek, needs MIRACL and tcl libs.
	##      https://web.archive.org/web/20120122020640/http://fish.secure.la
	##
	## 2. OR FiSH-irssi: same as 1. but compile using it's newer "DH1080.c"
	##    instead. No miracl needed, see second link for instructions:
	##      https://github.com/falsovsky/FiSH-irssi
	##      https://github.com/orkim/dh1080_tcl
	##
	## 3. OR weechat-fish: use included "fishwrap.py", set fishpy
	##    to "pzs-ng/plugins/fishwrap.py" (and set blowso variable to "").
	##    Also needs crypto module (e.g. apt install python3-pycryptodome)
	##      https://weechat.org/files/scripts/fish.py
	##
	variable blowso ""
	variable fishpy "pzs-ng/plugins/fishwrap.py"
	##
	## NickDb Settings #####################################################
	##
	## NickDb allows you to link IRC users to their FTP accounts. With this
	## enabled you can restrict IRC commands only to respond to specific users
	## based on their groups.
	##
	## If the following options are disabled, NickDb is NOT required.
	##
	## Only respond to trusted users. (Set to "" to disable)
	##    Example: variable trustedUsers "!=notthisgroup *"
	variable trustedUsers ""
	##
	## Only allow these users to get/set new topics via the
	## GETTOPIC/SETTOPIC ftpd commands. (Set to "" to disable)
	##    Example: variable topicUsers "=siteops"
	variable topicUsers ""
	##
	## TOPIC Settings ######################################################
	##
	## Above setting also related
	##
	## Set disable(SETTOPIC) to 1 if you dont want the bot to message the
	## chan with the new topic
	set ${np}::disable(SETTOPIC)    1
	set ${np}::disable(GETTOPIC)    0
	##
	## Optionally set in ngBot.conf:
	##   set ${np}::redirect(SETTOPIC)   "#chan1"
	##   set ${np}::redirect(GETTOPIC)   "#chan2"
	##
	## Trigger (Leave blank to disable)
	variable topictrigger "!topic"
	##
	### END of Config ######################################################

	variable blowversion "20270102"

	variable events [list "SETTOPIC" "GETTOPIC"]

	variable scriptFile [info script]

	interp alias {} IsTrue {} string is true -strict
	interp alias {} IsFalse {} string is false -strict

	####
	# Blow::Debug
	#
	# Pretty self-explanatory
	#
	proc Debug {msg} {
		variable np
		variable ${np}::debugmode
		if {[IsTrue [set ${np}::debugmode]]} {
			putlog "\[ngBot\] Blow :: $msg"
		}
	}

	####
	# Blow::Error
	#
	# Pretty self-explanatory
	#
	proc Error {error} {
		putlog "\[ngBot\] Blow Error :: $error"
	}

	####
	# Blow::SetTopic
	#
	# Sets a new topic for a channel
	#
	proc SetTopic {channel topic} {
		variable ns
		#set topic [join $topic]
		set key [${ns}::getKey $channel]
		if {[IsTrue [${ns}::matchChan $channel]]} {
			putquick "TOPIC $channel :$topic"
			return True
		}
		return False
	}

	####
	# Blow::GetTopic
	#
	# Returns the current topic for $channel
	#
	proc GetTopic {channel} {
		variable ns
		set topic [topic $channel]
		set key [${ns}::getKey $channel]
		if {[string equal $key ""]} { return $topic }
		
		set ltopic [split $topic]
		if {[IsTrue [${ns}::matchChan $channel]] && [string equal [lindex $ltopic 0] "+OK"]} {
			set topic [decrypt $key [lindex $ltopic 1]]
		}
		return $topic
	}

	####
	# Blow::breakLine
	#
	# Breaks input into parts
	#
	proc breakLine {line lineArr} {
		variable maxLength
		upvar $lineArr broken

		array unset broken
		set length [string length $line]
		if {$length == 0 || $maxLength <= 0} {
			set broken(0) $line
			return True
		}

		set pos 0
		set i 0
		while {$pos < $length} {
			set rem [expr {$length - $pos}]
			if {$rem <= $maxLength} {
				set broken($i) [string range $line $pos end]
				break
			}
			set chunk [string range $line $pos [expr {$pos + $maxLength}]]
			set sp [string last " " $chunk]
			if {$sp > 0} {
				set broken($i) [string range $chunk 0 [expr {$sp - 1}]]
				set pos [expr {$pos + $sp + 1}]
			} else {
				set broken($i) [string range $line $pos [expr {$pos + $maxLength - 1}]]
				set pos [expr {$pos + $maxLength}]
			}
			incr i
		}
		return True
	}

	####
	# Blow::isMsgEncrypted
	#
	# Call this function to see if a message is encrypted
	#
	proc isMsgEncrypted {} {
		global blowEncryptedMessage
		if {[info exists blowEncryptedMessage]} {return True}
		return False
	}

	####
	# Blow::reEscape
	#
	# Escapes all non-alfanumeric for use in a regexp
	#
	proc reEscape {str} {
		regsub -all {\W} $str {\\&}
	}


	####
	# Blow::getKey
	#
	# Returns key associated with $target
	#
	proc getKey {target} {
		variable keyx
		variable blowkey
		variable mainChan

		set ltarget [string tolower [string trim $target "\""]]
		if {[info exists blowkey($ltarget)]} {
			return $blowkey($ltarget)
		}
		if {[info exists blowkey($target)]} {
			return $blowkey($target)
		}

		# Fallback for legacy configs with mixed-case or quoted keys added after init.
		foreach k [array names blowkey] {
			if {[string equal [string tolower [string trim $k "\""]] $ltarget]} {
				return $blowkey($k)
			}
		}

		if {![string equal $mainChan ""] && ![IsTrue $keyx]} {
			if {[info exists blowkey($mainChan)]} {
				return $blowkey($mainChan)
			}
			set lmain [string tolower [string trim $mainChan "\""]]
			if {[info exists blowkey($lmain)]} {
				return $blowkey($lmain)
			}
		}

		return
	}

	####
	# Blow::matchChan
	#
	# checks if $chan is defined in the blowkey array
	#
	proc matchChan {target} {
		variable blowkey

		set ltarget [string tolower [string trim $target "\""]]
		if {[info exists blowkey($ltarget)] || [info exists blowkey($target)]} {
			return 1
		}
		foreach k [array names blowkey] {
			if {[string equal [string tolower [string trim $k "\""]] $ltarget]} {
				return 1
			}
		}

		return 0
	}

	####
	# Blow::encryptThis
	#
	# checks if the outgoing command matches PRIVMSG or NOTICE
	#
	proc encryptThis {text} {
		foreach type [list "PRIVMSG " "NOTICE " "TOPIC "] {
			if {[string equal -nocase -length [string length $type] $text $type]} {
				return 1
			}
		}

		return 0
	}

	proc is_trustedusers {} {
		variable trustedUsers

		if {[info exists trustedUsers]} {
			if {[regexp -- {^([*]|)$} $trustedUsers]} { return 1 }
		}

		return 0
	}

	proc is_topicusers {} {
		variable topicUsers

		if {[info exists topicUsers]} {
			if {[regexp -- {^([*]|)$} $topicUsers]} { return 1 }
		}

		return 0
	}

	proc is_keyxusers {} {
		variable keyxUsers

		if {[info exists keyxUsers]} {
			if {[regexp -- {^([*]|)$} $keyxUsers]} { return 1 }
		}

		return 0
	}

	####
	# Blow::keyx_nick
	#
	# Called on nick events. Moves the blowkey and in-flight keyx state from the old nickname to the new nickname, if any exist.
	#
	proc keyx_nick {nick host hand chan newnick} {
		variable ns
		variable blowkey
		variable blowinit
		variable blowinit_cbc
		variable keyxstyle
		variable keyxtimer
		variable keyxqueue
		variable keyxTimeout

		set lnick [string tolower $nick]
		set lnew  [string tolower $newnick]

		# Move blowkey (matching case-insensitively in case stored with different casing).
		foreach k [array names blowkey] {
			if {[string equal -nocase $k $nick]} {
				set blowkey($newnick) $blowkey($k)
				if {$k ne $newnick} { unset blowkey($k) }
				break
			}
		}

		foreach var [list "blowinit" "blowinit_cbc" "keyxstyle" "keyxqueue"] {
			upvar 0 $var arr
			if {[info exists arr($lnick)]} {
				set arr($lnew) $arr($lnick)
				if {$lnick ne $lnew} { unset arr($lnick) }
			}
		}
		if {[info exists keyxtimer($lnick)]} {
			catch {killutimer $keyxtimer($lnick)}
			unset keyxtimer($lnick)
			set timeout [expr { [string is integer -strict $keyxTimeout] && $keyxTimeout > 0 ? $keyxTimeout : 120 }]
			set keyxtimer($lnew) [utimer $timeout [list ${ns}::keyx_queue_delete $lnew]]
		}
	}

	proc keyx_set_blowkey {nick value} {
		variable blowkey

		foreach k [array names blowkey] {
			if {[string equal -nocase $k $nick] && $k ne $nick} {
				unset blowkey($k)
			}
		}
		set blowkey($nick) $value
	}

	proc keyx_generate {target name_public {name_private ""}} {
		variable ns
		variable blowso
		variable blowinit
		variable fishpy

		set ltarget [string tolower $target]

		# When initiating ($name_private == ""), do not overwrite an in-flight handshake.
		if {$name_private == "" && [info exists blowinit($ltarget)]} {
			return 0
		}

		upvar $name_public key_public
		if {$name_private != ""} { upvar $name_private key_private }

		## IMPORTANT: the 2 variables should be at least 200 bytes each!
		## You might run into a crash, if they are too small!
		set key_private [string repeat x 300]
		set key_public [string repeat x 300]

		# Overwrites the variables with the generated values.
		if {![string equal $blowso ""]} {
			if {[catch {DH1080gen $key_private $key_public} err]} {
				${ns}::Error "DH1080gen failed: $err"
				return 0
			}
			# remove null termination char from c string
			regsub -all {\000.*} $key_public "" key_public
			regsub -all {\000.*} $key_private "" key_private
		} elseif {![string equal $fishpy ""]} {
			if {[catch {exec -- $fishpy DH1080gen $key_private $key_public} out]} {
				${ns}::Error "fishpy DH1080gen failed: $out"
				return 0
			}
			lassign $out key_private key_public
		} else {
			return 0
		}

		# Only set blowinit if we're initiating the handshake.
		if {$name_private == ""} {
			set blowinit($ltarget) $key_private
		}

		return 1
	}

	proc keyx_init {target} {
		variable ns
		variable keyxCbc
		variable keyxCbcStyle
		variable keyxstyle
		variable blowinit_cbc
		variable keyxtimer
		variable keyxTimeout

		set ltarget [string tolower $target]

		if {[${ns}::keyx_generate $target my_key_pub]} {
			if {[IsTrue $keyxCbc]} {
				set style $keyxCbcStyle
				if {[info exists keyxstyle($ltarget)]} {
					set style $keyxstyle($ltarget)
				}
				set blowinit_cbc($ltarget) 1
				if {[string equal -nocase $style "mircryption"]} {
					putquick2 "NOTICE $target :DH1080_INIT_cbc $my_key_pub"
					${ns}::Debug "keyx_init: Sending DH1080 public key to $target (Mircryption CBC mode)."
				} else {
					putquick2 "NOTICE $target :DH1080_INIT $my_key_pub CBC"
					${ns}::Debug "keyx_init: Sending DH1080 public key to $target (FiSH CBC mode)."
				}
			} else {
				set blowinit_cbc($ltarget) 0
				putquick2 "NOTICE $target :DH1080_INIT $my_key_pub"
				${ns}::Debug "keyx_init: Sending DH1080 public key to $target (ECB mode)."
			}
			if {![info exists keyxtimer($ltarget)]} {
				set timeout [expr { [string is integer -strict $keyxTimeout] && $keyxTimeout > 0 ? $keyxTimeout : 120 }]
				set keyxtimer($ltarget) [utimer $timeout [list ${ns}::keyx_queue_delete $ltarget]]
			}
		}
	}

	proc keyx_bind {nick host handle text dest} {
		variable np
		variable ns
		variable keyx
		variable keyxUsers
		variable blowso
		variable blowkey
		variable blowinit
		variable blowinit_cbc
		variable keyxstyle
		variable fishpy
		variable keyxCbc
		variable keyxCbcForce

		if {![IsTrue $keyx]} {
			${ns}::Debug "Key exchange is disabled!"
			return
		}

		if {![${ns}::is_keyxusers]} {
			set ftp_user [${ns}::GetFtpUser $nick]

			if {![${ns}::GetInfo $ftp_user ftp_group ftp_flags]} {
				return
			}

			if {![${np}::rightscheck $keyxUsers $ftp_user $ftp_group $ftp_flags]} {
				return
			}
		}

		set lnick [string tolower $nick]
		set tokens [regexp -all -inline {\S+} $text]
		set cmd [string toupper [lindex $tokens 0]]
		set his_key_pub [lindex $tokens 1]
		set len [string length $his_key_pub]
		set is_mircryption_cbc [expr {$cmd eq "DH1080_INIT_CBC" || $cmd eq "DH1080_FINISH_CBC"}]
		set is_fish_cbc [expr {!$is_mircryption_cbc && [string equal -nocase [lindex $tokens 2] "CBC"]}]
		set is_cbc [expr {$is_mircryption_cbc || $is_fish_cbc}]

		switch -- $cmd {
			DH1080_INIT -
			DH1080_INIT_CBC {
				if {!$is_cbc && [IsTrue $keyxCbcForce]} {
					${ns}::Debug "keyx_bind: ignoring ECB $cmd from $nick (keyxCbcForce enabled)."
					return 1
				}
				if {$len < 178 || $len > 182 || ![regexp {^[A-Za-z0-9+/=]+$} $his_key_pub]} {
					${ns}::Debug "keyx_bind: ignoring malformed DH1080 public key from $nick"
					return 1
				}
				if {[${ns}::keyx_generate $nick my_key_pub my_key_prv]} {
					set secret $his_key_pub
					if {![string equal $blowso ""]} {
						if {[catch {DH1080comp $my_key_prv $secret} err]} {
							${ns}::Error "DH1080comp failed for $nick: $err"
							return 1
						}
						regsub -all {\000.*} $secret "" secret
					} elseif {![string equal $fishpy ""]} {
						if {[catch {exec -- $fishpy DH1080comp $my_key_prv $secret} secret]} {
							${ns}::Error "fishpy DH1080comp failed for $nick: $secret"
							return 1
						}
						set secret [string trim $secret]
					} else {
						return 1
					}
					if {[string equal $secret ""]} {
						${ns}::Error "keyx_bind: empty shared secret for $nick"
						return 1
					}

					if {$is_mircryption_cbc} {
						putquick2 "NOTICE $nick :DH1080_FINISH_cbc $my_key_pub"
						${ns}::keyx_set_blowkey $nick "cbc:$secret"
						set keyxstyle($lnick) "mircryption"
						set mode_msg " (Mircryption CBC mode)"
					} elseif {$is_fish_cbc} {
						putquick2 "NOTICE $nick :DH1080_FINISH $my_key_pub CBC"
						${ns}::keyx_set_blowkey $nick "cbc:$secret"
						set keyxstyle($lnick) "fish"
						set mode_msg " (FiSH CBC mode)"
					} else {
						putquick2 "NOTICE $nick :DH1080_FINISH $my_key_pub"
						${ns}::keyx_set_blowkey $nick $secret
						set mode_msg " (ECB mode)"
					}
					${ns}::Debug "keyx_bind: Received DH1080 public key from $nick. Sending DH1080 public key to $nick${mode_msg}."

					${ns}::keyx_queue_flush $nick
					${ns}::keyx_queue_delete $nick

					return 1
				}
			}
			DH1080_FINISH -
			DH1080_FINISH_CBC {
				if {[info exists blowinit($lnick)]} {
					if {!$is_cbc && [IsTrue $keyxCbcForce]} {
						${ns}::Debug "keyx_bind: rejecting ECB $cmd from $nick (keyxCbcForce enabled)."
						${ns}::keyx_queue_delete $nick
						return 1
					}
					if {$len < 178 || $len > 182 || ![regexp {^[A-Za-z0-9+/=]+$} $his_key_pub]} {
						${ns}::Debug "keyx_bind: ignoring malformed DH1080 public key from $nick"
						${ns}::keyx_queue_delete $nick
						return 1
					}
					set secret $his_key_pub
					if {![string equal $blowso ""]} {
						if {[catch {DH1080comp $blowinit($lnick) $secret} err]} {
							${ns}::Error "DH1080comp failed for $nick: $err"
							${ns}::keyx_queue_delete $nick
							return 1
						}
						regsub -all {\000.*} $secret "" secret
					} elseif {![string equal $fishpy ""]} {
						if {[catch {exec -- $fishpy DH1080comp $blowinit($lnick) $secret} secret]} {
							${ns}::Error "fishpy DH1080comp failed for $nick: $secret"
							${ns}::keyx_queue_delete $nick
							return 1
						}
						set secret [string trim $secret]
					} else {
						${ns}::keyx_queue_delete $nick
						return 1
					}
					if {[string equal $secret ""]} {
						${ns}::Error "keyx_bind: empty shared secret for $nick"
						${ns}::keyx_queue_delete $nick
						return 1
					}

					set init_was_cbc [expr {[info exists blowinit_cbc($lnick)] && $blowinit_cbc($lnick)}]
					if {$init_was_cbc && $is_cbc} {
						${ns}::keyx_set_blowkey $nick "cbc:$secret"
						if {$is_mircryption_cbc} {
							set keyxstyle($lnick) "mircryption"
							set mode_msg " (Mircryption CBC mode)"
						} else {
							set keyxstyle($lnick) "fish"
							set mode_msg " (FiSH CBC mode)"
						}
					} else {
						${ns}::keyx_set_blowkey $nick $secret
						set mode_msg " (ECB mode)"
					}
					${ns}::Debug "keyx_bind: Received DH1080 public key from $nick${mode_msg}."

					${ns}::keyx_queue_flush $nick
					${ns}::keyx_queue_delete $nick

					return 1
				}
			}
			DH1024_INIT {
				# NOT SUPPORTED!
			}
			DH1024_FINISH {
				# NOT SUPPORTED!
			}
		}
	}

	proc keyx_queue {target type command text {option ""}} {
		variable ns
		variable keyxtimer
		variable keyxqueue
		variable keyxTimeout

		set ltarget [string tolower $target]

		# Clean up the queue and pending handshake if keyx isnt completed
		# within keyxTimeout seconds.
		if {![info exists keyxtimer($ltarget)]} {
			set timeout [expr { [string is integer -strict $keyxTimeout] && $keyxTimeout > 0 ? $keyxTimeout : 120 }]
			set keyxtimer($ltarget) [utimer $timeout [list ${ns}::keyx_queue_delete $ltarget]]
		}

		lappend keyxqueue($ltarget) $type $command $text $option
	}

	proc keyx_queue_delete {target} {
		variable keyxqueue
		variable keyxtimer
		variable blowinit
		variable blowinit_cbc

		set ltarget [string tolower $target]

		if {[info exists keyxtimer($ltarget)]} {
			catch {killutimer $keyxtimer($ltarget)}
			unset keyxtimer($ltarget)
		}
		catch {unset keyxqueue($ltarget)}
		catch {unset blowinit($ltarget)}
		catch {unset blowinit_cbc($ltarget)}
	}

	proc keyx_queue_flush {target} {
		variable ns
		variable keyxqueue

		set ltarget [string tolower $target]
		set key [${ns}::getKey $target]
		if {![info exists keyxqueue($ltarget)] || [string equal $key ""]} { return }

		foreach {type command text option} $keyxqueue($ltarget) {
			${ns}::put_encrypted $target $type $command $text $key $option
		}

		${ns}::keyx_queue_delete $target
	}

	####
	# Blow::IrcTopic
	#
	# Wraps up the arguments of !topic nicely and shows topic OR sends new topic to chan
	proc IrcTopic {nick host handle channel text} {
		variable ns
		variable np
		variable topicUsers
		variable ${np}::disable
		variable ${np}::redirect
		if {[string equal $text ""] } {
			if {[info exists disable(GETTOPIC)] && $disable(GETTOPIC) == 1} { return }
			set topic [${ns}::GetTopic $channel]
			set msg [${np}::ng_format "GETTOPIC" "DEFAULT" [list $topic]]
			if {[info exists redirect(GETTOPIC)] && ![string equal $redirect(GETTOPIC) ""]} {
				${np}::sndall GETTOPIC DEFAULT $msg
			} else {
				${np}::sndone $channel $msg
			}
		} else {
			if {[${ns}::is_topicusers]} {
				if {[IsTrue [${ns}::SetTopic $channel "$text"]]} {
					${ns}::Debug "Topic for $channel set: $text"
				}

				return
			}
			set ftpUser [${ns}::GetFtpUser $nick]
			if {[${ns}::GetInfo $ftpUser ftpGroup ftpFlags] && [${np}::rightscheck $topicUsers $ftpUser $ftpGroup $ftpFlags] && [IsTrue [${ns}::SetTopic $channel "$text"]]} {
				${ns}::Debug "Topic for $channel set: $text"
			} else {
				${ns}::Debug "Unauthorized user: $nick"
			}
		}
	}

	####
	# Blow::encryptedIncomingHandler
	#
	# Takes care of incoming messages and checks if they are bound to any command
	#
	proc encryptedIncomingHandler {nick uhost handle args} {
		variable ns
		variable keyx
		variable blowkey
		variable blowinit
		variable checkCbc
		variable checkCbcMsg

		global lastbind blowEncryptedMessage botnick

		# Find out if its a PUB or MSG bind.
		if {[set ispub [expr { [llength $args] == 2 ? 1 : 0 }]]} {
			# From the eggdrop Tcl manual: "PUBM binds are processed before PUB binds."
			set bind { "pubm" "pub" }
			set text [lindex $args 1]
			set target [lindex $args 0]
		} else {
			# From the eggdrop Tcl manual: "MSGM binds are processed before MSG binds."
			set bind { "msgm" "msg" }
			set text [lindex $args 0]
			set target $nick
		}

		set key [${ns}::getKey $target]
		set cbcText [IsTrue [string match "\\**" $text]]

		# If we received an encrypted private message, don't have a key
		# for the user and it was trigger by a MSG bind, reinit a key exchange.
		if {[IsTrue $keyx] && ![IsTrue [${ns}::matchChan $target]] && !$ispub} {
			if { $checkCbc > 0 && ![IsTrue $cbcText] } {
				putserv "PRIVMSG $nick :$checkCbcMsg"
				return 1
			}
			if {![info exists blowinit([string tolower $target])]} {
				${ns}::keyx_init $target

				putserv "PRIVMSG $target :Unable to decrypt last message, redid key exchange. Please try again."
			}
		}

		if {[string equal $key ""]} {
			return
		}

		if { $checkCbc > 0 && [IsTrue [string match "cbc:*" $key]] && ![IsTrue $cbcText] } {
			if {[IsTrue [${ns}::matchChan $target]] && $ispub} {
				if {$checkCbc == 2} {
					putserv "PRIVMSG $target :$nick: $checkCbcMsg"
				}
				if {$checkCbc == 3 || $checkCbc == 4} {
					if {[botisop $target] && [onchan $nick $target]} {
						putkick $target $nick $checkCbcMsg
					}
				}
				if {$checkCbc == 4} {
					set userHost [getchanhost $nick]
					if {[string equal "" $userHost]} {
						set userHost "*@*"
					}
					newchanban $target $nick!$userHost $botnick $checkCbcMsg
				}
				return
			} elseif {!$ispub} {
				if {$checkCbc >= 2} {
					putserv "PRIVMSG $nick :$checkCbcMsg"
				}
				return
			}
		}

		set tmp [split [decrypt $key $text]]
		set firstword [lindex $tmp 0]
		set fulltext [join $tmp]
		# From the eggdrop server help: "exclusive-binds:
		#   This setting configures PUBM and MSGM binds to be exclusive of PUB and MSG binds."
		set mExecuted 0
		##${ns}::Debug "received encrypted message: $tmp"
		foreach bindtype $bind {
			set ismask [expr {[string equal $bindtype "pubm"] || [string equal $bindtype "msgm"]}]
			if {!$ismask && $mExecuted} {
				continue
			}
			foreach item [binds $bindtype] {
				set lastbind [lindex $item 2]
				if {[string equal $lastbind "+OK"]} {
					continue
				}
				if {!$ismask && ![string equal $lastbind $firstword]} {
					continue
				}
				if {![string equal [lindex $item 1] "-|-"] && ![string equal [lindex $item 1] "*|*"] && ![matchattr $handle [lindex $item 1] $target]} {
					continue
				}
				set targchan "*"
				if {[string equal $bindtype "pubm"]} {
					set targchan [lindex $lastbind 0]
					if {[string equal $targchan "%"]} {
						set targchan "*"
					}
					set lastbind [lrange $lastbind 1 end]
				}
				## execute bound proc
				if {[string match $targchan $target]} {
					if {$ismask &&
					    [regexp "[string map {\\* .* \\? . \\% \\S* \\~ \\s+} "[reEscape "[join $lastbind]"]"]" $fulltext]} {
						set blowEncryptedMessage 1
						if {[info exists exclusive-binds] && ${::exclusive-binds}} {
							set mExecuted 1
						}
						if {$ispub} {
							eval [lindex $item 4] \$nick \$uhost \$handle \$target {$fulltext}
						} else {
							eval [lindex $item 4] \$nick \$uhost \$handle {$fulltext}
						}
						unset -nocomplain blowEncryptedMessage
					} elseif {!$ismask && !$mExecuted} {
						set blowEncryptedMessage 1
						# Use "eval" to expand the callback script, for example:
						# bind pub -|- !something [list PubCommand MyEvent]
						# proc PubCommand {event nick uhost handle chan text} {...}
						if {$ispub} {
							eval [lindex $item 4] \$nick \$uhost \$handle \$target {[join [lrange $tmp 1 end]]}
						} else {
							eval [lindex $item 4] \$nick \$uhost \$handle {[join [lrange $tmp 1 end]]}
						}
						unset -nocomplain blowEncryptedMessage
					}
				}
			}
		}
	}

	####"
	# Blow::unencryptedIncomingHandler
	#
	# Takes care of unencrypted incoming messages. Ignores *ALL* input from unknown users if $trustedUsers is set.
	#
	proc unencryptedIncomingHandler {from keyword text} {
		variable ns
		variable np
		variable keyx
		variable blowkey
		variable trustedUsers
		variable allowUnencrypted
		variable keyxAllowUnencrypted
		variable allowDCC

		set nick [lindex [split $from "!"] 0]
		#set uhost [lindex [split $from "!"] 1]
		set target [lindex [split $text] 0]
		#set handle [nick2hand $nick]

		if { [IsTrue $allowDCC] && [string match ":\001DCC CHAT *" [string range $text [string first : $text] end]] } {
			${ns}::Debug "DCC chat allowed: $text"
			return 0;
		}

		if {![${ns}::is_trustedusers]} {
			set ftpUser ""
			if {[catch {set ftpUser [${ns}::GetFtpUser $nick]} error] || [string equal $ftpUser ""]} {
				${ns}::Debug "Error while grabbing \$ftpuser by nick $nick, error: $error"
				return 1
			}
			if {[${ns}::GetInfo $ftpUser ftpGroup ftpFlags]} {
				if {![${np}::rightscheck $trustedUsers $ftpUser $ftpGroup $ftpFlags]} {
					${ns}::Debug "Rightscheck failed, user: $ftpUser, data: [lindex [split $text ":"] 1]"
					return 1
				}
			} else {
				${ns}::Debug "GetInfo failed, user: $ftpUser"
				return 1
			}
		}

		if { [IsTrue $allowUnencrypted] || [string match ":+OK *" [string range $text [string first : $text] end]] } {
			return 0
		} else {
			# If we received an unencrypted private message and its target isn't a
			# channel, evaluate it. The output commands will deal with the
			# key exchange initiation and encryption.
			if {[IsTrue $keyx] && [regexp -- {^[^&#]} $target] && [IsTrue $keyxAllowUnencrypted]} {
				set lnick [string tolower $nick]
				foreach k [array names blowkey] {
					if {[string tolower $k] eq $lnick} {
						unset blowkey($k)
					}
				}

				return 0
			}

			return 1
		}
	}

	####
	# Blow::GetInfo
	#
	# gets $group and $flags from the userfile
	#
	proc GetInfo {ftpUser groupVar flagsVar} {
		variable ns
		variable np
		variable ${np}::location
		upvar $groupVar group $flagsVar flags

		set file "$location(USERS)/$ftpUser"
		# Linux will give an error if you open a directory and try to read from it.
		if {![file isfile $file]} {
			${ns}::Error "Invalid user file for \"$ftpUser\" ($file)."
			return 0
		}

		set group ""; set flags ""
		if {[catch {set handle [open $file r]} error] == 0} {
			set data [read $handle]
			close $handle
			foreach line [split $data "\n"] {
				set line [split $line]
				switch -exact -- [lindex $line 0] {
					"FLAGS" {set flags [lindex $line 1]}
					"GROUP" {set group [lindex $line 1]}
				}
			}
			## SITE DELUSER adds flag 6 without clearing groups/other flags.
			if {[string first "6" $flags] != -1} {
				${ns}::Debug "Rejecting deleted user \"$ftpUser\" (flag 6)."
				return 0
			}
			return 1
		} else {
			${ns}::Error "Unable to open user file for \"$ftpUser\" ($error)."
			return 0
		}
	}

	# Outgoing messages
	proc put_bind {type text {option ""}} {
		variable ns
		variable keyx
		variable blowinit
		variable maxLength
		variable allowUnencrypted

		# Only allow valid procs to be called.
		switch -nocase -- $type {
			quick - serv - help {}
			default { return }
		}

		set ltext [split $text]
		set target [lindex $ltext 1]
		set ltarget [string tolower $target]
		set key [${ns}::getKey $target]
		set encThis [IsTrue [${ns}::encryptThis $text]]

		# Key exchange is turned on, message is not being sent to a channel,
		# we're supposed to encrypt this type of message and there isnt
		# already a key for this target.
		if {[IsTrue $keyx] && $encThis && [string length $target] > 0 && \
			[string index $target 0] ne "#" && [string index $target 0] ne "&" && [string equal $key ""]} {
			 # Initiate if we haven't already.
			if {![info exists blowinit($ltarget)]} {
				# Will set blowinit($ltarget)
				${ns}::keyx_init $target
			}
		}

		if {$encThis} {
			if {![string equal $key ""] || [info exists blowinit($ltarget)]} {
				## we have to encrypt this
				set command [lindex $ltext 0]

				set pos [string first : $text]
				if {$pos == -1 || [string equal $pos " "]} {
					${ns}::Error "BOGUS MESSAGE"
					return
				}
				set message [string range $text [incr pos] end]

				if {[string length $message] > $maxLength} {
					## start splitting
					${ns}::breakLine $message lineArr
					for {set i 0} {[info exists lineArr($i)]} {incr i} {
						${ns}::put_encrypted $target $type $command $lineArr($i) $key $option
					}
				} else {
					## message is short enough to fit on one line
					${ns}::put_encrypted $target $type $command $message $key $option
				}
			} elseif {[IsTrue $allowUnencrypted]} {
				## message for undefined channel
				${ns}::put_unencrypted $type $text $option
			}
		} else {
			## we're sending a command (MODE/JOIN/WHATEVER)
			${ns}::put_unencrypted $type $text $option
		}
	}

	proc put_unencrypted {type text {option ""}} {
		if {$option == ""} {
			put${type}2 $text
		} else {
			put${type}2 $text $option
		}
	}

	proc put_encrypted {target type command text key {option ""}} {
		variable ns

		if {![string equal $key ""]} {
			if {$option == ""} {
				put${type}2 "$command $target :+OK [encrypt $key $text]"
			} else {
				put${type}2 "$command $target :+OK [encrypt $key $text]" $option
			}
		} else {
			${ns}::keyx_queue $target $type $command $text $option
		}
	}

	####
	# Blow::LogEvent
	#
	# Called on logevents (facilitated by ngBot)
	#
	proc LogEvent {event section logData} {
		variable ns
		${ns}::Debug "LogEvent {$event $section $logData} called"
		if {![string equal "SETTOPIC" $event]} {return 1}
			set channel [lindex $logData 0]
			set topic [lindex $logData 1]
			if {[IsFalse [${ns}::SetTopic $channel $topic]]} {
			${ns}::Debug "Unable to set topic"
		}
		return 1
	}

	proc keyx_quit {nick uhost handle chan {text ""}} {
		variable blowkey
		variable keyxstyle
		variable blowinit

		set lnick [string tolower $nick]
		unset -nocomplain blowkey($lnick) blowkey($nick) keyxstyle($lnick) blowinit($lnick)
	}

	####
	# Blow::Init
	#
	# Called on initialization
	#
	proc init {args} {
		variable ns
		variable np
		variable keyx
		variable blowkey
		variable mainChan
		variable blowso
		variable fishpy
		variable events
		variable topicUsers
		variable trustedUsers
		variable allowUnencrypted
		variable scriptFile
		variable blowversion
		variable topictrigger
		variable ${np}::cmdpre
		variable ${np}::variables
		variable ${np}::disable
		variable ${np}::msgtypes
		variable ${np}::precommand

		if {![${ns}::is_trustedusers] || ![${ns}::is_topicusers] || ![${ns}::is_keyxusers]} {
			if {![namespace exists [namespace parent]::NickDb]} {
				${ns}::Error "Unable to find NickDb plugin."
				return -code -1
			}

			namespace import [namespace parent]::NickDb::*
		}

		if {[IsTrue $keyx]} {
			if {![string equal $blowso ""]} {
				if {[catch {load $blowso} error]} {
					${ns}::Error "$error"
					return -code -1
				}
			} elseif {![string equal $fishpy ""]} {
				if {![file exists $fishpy]} {
					${ns}::Error "$fishpy does not exist"
					return -code -1
				}
			} elseif {[string equal $blowso ""] && [string equal $fishpy ""]} {
				${ns}::Error "No DH key exchange method set"
				return -code -1
			}
		}

		set aliases [interp aliases]
		foreach cmd {putquick putserv puthelp} {
			if {[lsearch $aliases $cmd] != -1 || [catch {info args $cmd}] == 0 || [info commands $cmd] == ""} {
				${ns}::Error "Output procs have already been renamed. Make sure no other blowfish scripts are loaded and \002.restart\002."
				return -code -1
			}
		}

		## Intercept putquick, putserv and puthelp, and replace it with our own version
		catch {rename ::putquick ::putquick2}
		catch {rename ::putserv ::putserv2}
		catch {rename ::puthelp ::puthelp2}

		interp alias {} putquick {} ${ns}::put_bind "quick"
		interp alias {} putserv {} ${ns}::put_bind "serv"
		interp alias {} puthelp {} ${ns}::put_bind "help"

		set variables(SETTOPIC)  "%channel %topic"
		set variables(GETTOPIC)  "%topic"

		set theme_file [file normalize "[pwd]/[file rootname $scriptFile].zpt"]
                if {[file isfile $theme_file]} {
                        ${np}::loadtheme $theme_file true
                }

		## Register the event handler.
		foreach event $events {
			lappend msgtypes(DEFAULT) "$event"
		}

		## Normalize legacy blowkey("#chan") / mixed-case keys for O(1) lookup.
		foreach k [array names blowkey] {
			set lk [string tolower [string trim $k "\""]]
			if {$k ne $lk} {
				set blowkey($lk) $blowkey($k)
				unset blowkey($k)
			}
		}
		if {[info exists mainChan] && $mainChan ne ""} {
			set mainChan [string tolower [string trim $mainChan "\""]]
		}

		## Initialize our encrypted incoming handler
		## Binds to input from irc
		bind pub - +OK ${ns}::encryptedIncomingHandler
		bind msg - +OK ${ns}::encryptedIncomingHandler
		bind raw - PRIVMSG ${ns}::unencryptedIncomingHandler
		if {[IsTrue $keyx]} {
			bind nick - * ${ns}::keyx_nick
			bind sign - * ${ns}::keyx_quit
			bind notc - "DH1080_INIT *" ${ns}::keyx_bind
			bind notc - "DH1080_FINISH *" ${ns}::keyx_bind
			bind notc - "DH1080_INIT_cbc *" ${ns}::keyx_bind
			bind notc - "DH1080_FINISH_cbc *" ${ns}::keyx_bind
		}
		if {([info exists topictrigger]) && (![string equal $topictrigger ""])} {
			bind pub - $topictrigger ${ns}::IrcTopic
		}

		## Binds to input from the ftp
		lappend precommand(SETTOPIC) ${ns}::LogEvent

		putlog "\[ngBot\] Blow :: Loaded successfully (Version: $blowversion)."
	}

	####
	# Blow::DeInit
	#
	# Called on rehash; unregisters the event handler.
	#
	proc deinit {args} {
		variable ns
		variable np
		variable events
		variable keyxtimer
		variable topictrigger
		variable keyx
		variable ${np}::cmdpre
		variable ${np}::msgtypes

		## Remove event callbacks.
		if {[info commands "putquick2"] != ""} {
			interp alias {} putquick {}
			catch {rename ::putquick2 ::putquick}
		}
		if {[info commands "putserv2"] != ""} {
			interp alias {} putserv {}
			catch {rename ::putserv2  ::putserv}
		}
		if {[info commands "puthelp2"] != ""} {
			interp alias {} puthelp {}
			catch {rename ::puthelp2  ::puthelp}
		}

		foreach timer [array names keyxtimer] {
			catch {killutimer $keyxtimer($timer)}
		}

		## Remove the SETTOPIC and GETTOPIC values from msgtypes(DEFAULT)
		foreach event $events {
			if {[info exists msgtypes(DEFAULT)] && [set pos [lsearch -exact $msgtypes(DEFAULT) $event]] !=  -1} {
				set msgtypes(DEFAULT) [lreplace $msgtypes(DEFAULT) $pos $pos]
			}
		}

		# Remove binds
		catch {unbind pub - +OK ${ns}::encryptedIncomingHandler}
		catch {unbind msg - +OK ${ns}::encryptedIncomingHandler}
		catch {unbind raw - PRIVMSG ${ns}::unencryptedIncomingHandler}
		if {[IsTrue $keyx]} {
			catch {unbind nick - * ${ns}::keyx_nick}
			catch {unbind sign - * ${ns}::keyx_quit}
			catch {unbind notc - "DH1080_INIT *" ${ns}::keyx_bind}
			catch {unbind notc - "DH1080_FINISH *" ${ns}::keyx_bind}
			catch {unbind notc - "DH1080_INIT_cbc *" ${ns}::keyx_bind}
			catch {unbind notc - "DH1080_FINISH_cbc *" ${ns}::keyx_bind}
		}
		if {([info exists topictrigger]) && (![string equal $topictrigger ""])} {
			catch {unbind pub - $topictrigger ${ns}::IrcTopic}
		}

		namespace delete $ns
		return
	}
}
