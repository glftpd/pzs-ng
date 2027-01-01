################################################################################
#                                                                              #
#                  Games - Steam / RAWG Game Info Pzs-ng Plug-in               #
#              Replacement for the retired GameFAQs.tcl sitebot plug-in        #
#                                                                              #
# APIs:                                                                        #
# - Steam Store API (default, no API key required):                            #
#     https://store.steampowered.com/api/                                      #
# - RAWG Video Games Database (optional, multi-platform, requires free key):   #
#     https://api.rawg.io/api/                                                 #
#                                                                              #
################################################################################
#
# Description:
# - Announces game metadata from Steam and/or RAWG on NEWDIR, PRE, and IRC
#   trigger (!game), routed through ngBot's theme/sndall/sndone pipeline so
#   Blow.tcl encryption works automatically.
#
# Installation:
# 1. Copy this file (Games.tcl) and the plugin theme (Games.zpt) into your
#    pzs-ng sitebot's 'plugins' folder.
#
# 2. Edit the configuration options below (sections, provider, optional
#    rawg_apikey).
#
# 3. Add the following to your eggdrop.conf AFTER ngBot.tcl:
#    source pzs-ng/plugins/Games.tcl
#
# 4. Rehash or restart your eggdrop for the changes to take effect.
#
################################################################################

namespace eval ::ngBot::plugin::Games {
	variable ns [namespace current]

	variable games
	variable cache
	variable cacheOrder [list]

	## Config Settings ###############################
	##
	## Choose one of two settings, the first when using ngBot, the second when using dZSbot
	variable np [namespace qualifiers [namespace parent]]
	#variable np ""
	##
	## Provider selection:
	##   auto  - Use Steam first (or RAWG first for console releases when rawg_apikey is set),
	##           falling back to the other provider if no match is found.
	##   steam - Use Steam Store API only (no API key required).
	##   rawg  - Use RAWG API only (requires rawg_apikey).
	set games(provider) "auto"
	##
	## Optional RAWG API key (https://rawg.io/apidocs). Leave blank to use Steam only.
	set games(rawg_apikey) ""
	##
	## Steam storefront country code & language (used for price/release date formatting).
	set games(steam_cc) "US"
	set games(steam_lang) "english"
	##
	## Proxy settings (keep proxyhost "" for direct HTTPS via http+tls).
	## When proxyhost is non-empty, TclCurl is used.
	set games(proxytype) "socks5"
	set games(proxyhost) ""
	set games(proxyport) 8080
	set games(proxyuser) "username"
	set games(proxypass) "password"
	##
	## Sections to announce game info on NEWDIR / PRE.
	set games(sections) { "/site/incoming/games/" "/site/incoming/console/" }
	##
	## Timeout in milliseconds. (default: 4000)
	set games(timeout) 4000
	##
	## Announce when no data was found. (default: false)
	set games(announce-empty) false
	##
	## Channel trigger. (Leave blank to disable)
	set games(ctrigger) "!game"
	##
	## Private message trigger. (Leave blank to disable)
	set games(ptrigger) ""
	##
	## Skip announce for these directories.
	set games(ignore_dirs) {cd[0-9] dis[ck][0-9] dvd[0-9] codec cover covers extra extras sample subs vobsub vobsubs proof update updates crack crackfix dlc}
	##
	## List splitter (for genres, platforms, developers, publishers).
	set games(splitter) " / "
	##
	## Max characters for %games_description (0 = unlimited).
	set games(max_desc) 220
	##
	## In-memory cache TTL in seconds (0 = disabled) and max entries.
	set games(cache_ttl) 600
	set games(cache_max) 64
	##
	## Pre line regexp (same convention as TVMaze.tcl).
	## Default f00-pre example:
	set games(pre-regexp) {^"(.[^"]+)" ".[^"]*" ".[^"]*" "(.[^"]+)"}
	set games(pre-path)   "%2/%1"
	##
	## Disable announces. (0 = No, 1 = Yes)
	set ${np}::disable(GAMES)     0
	set ${np}::disable(GAMES-PRE) 0
	set ${np}::disable(GAMES-MSG) 0
	##
	## Convert empty or zero variables into something else.
	set ${np}::zeroconvert(%games_title)       "N/A"
	set ${np}::zeroconvert(%games_id)          "N/A"
	set ${np}::zeroconvert(%games_source)      "N/A"
	set ${np}::zeroconvert(%games_url)         "N/A"
	set ${np}::zeroconvert(%games_released)    "N/A"
	set ${np}::zeroconvert(%games_genres)      "N/A"
	set ${np}::zeroconvert(%games_platforms)   "N/A"
	set ${np}::zeroconvert(%games_developers)  "N/A"
	set ${np}::zeroconvert(%games_publishers)  "N/A"
	set ${np}::zeroconvert(%games_metacritic)  "N/A"
	set ${np}::zeroconvert(%games_rating)      "N/A"
	set ${np}::zeroconvert(%games_price)       "N/A"
	set ${np}::zeroconvert(%games_esrb)        "N/A"
	set ${np}::zeroconvert(%games_description) "N/A"
	##
	##################################################

	set games(version) "20270101"
	set games(useragent) "pzs-ng GamesPlugin/1.0"

	variable events [list "NEWDIR" "PRE"]
	variable scriptFile [info script]
	variable scriptName ${ns}::LogEvent

	variable output_order [list \
		title id source url released genres platforms \
		developers publishers metacritic rating price esrb description]

	if {[string equal "" $np]} {
		bind evnt -|- prerehash ${ns}::deinit
	}

	proc init {} {
		variable ns
		variable np
		variable ${np}::postcommand
		variable ${np}::variables

		variable events
		variable games
		variable scriptName
		variable scriptFile

		if {[string length $games(proxyhost)]} {
			if {[catch {package require TclCurl}]} {
				${ns}::Error "\"TclCurl\" package not found, unloading script."
				return -code -1
			}
		} else {
			if {[catch {package require http 2}]} {
				${ns}::Error "\"http\" package not found, unloading script."
				return -code -1
			}
			if {[catch {package require tls 1.7}]} {
				${ns}::Error "\"tls\" package not found, unloading script."
				return -code -1
			}
			::http::config -useragent $games(useragent)
			::http::register https 443 [list ::tls::socket -autoservername true]
			set games(_http_ready) 1
		}

		set variables(GAMES-MSG) "%games_title %games_id %games_source %games_url %games_released %games_genres %games_platforms %games_developers %games_publishers %games_metacritic %games_rating %games_price %games_esrb %games_description"
		set variables(GAMES) "$variables(NEWDIR) $variables(GAMES-MSG)"
		set variables(GAMES-PRE) "$variables(PRE) $variables(GAMES-MSG)"

		set theme_file [file normalize "[file rootname $scriptFile].zpt"]
		if {[file isfile $theme_file]} {
			${np}::loadtheme $theme_file true
		}

		foreach event $events {
			lappend postcommand($event) $scriptName
		}

		if {[info exists games(ctrigger)] && ![string equal $games(ctrigger) ""]} {
			bind pub -|- $games(ctrigger) ${ns}::Trigger
		}
		if {[info exists games(ptrigger)] && ![string equal $games(ptrigger) ""]} {
			bind msg -|- $games(ptrigger) ${ns}::Trigger
		}

		${ns}::Debug "Loaded successfully (Version: $games(version), Provider: $games(provider))."
	}

	proc deinit {args} {
		variable ns
		variable np
		variable ${np}::postcommand
		variable events
		variable scriptName

		foreach event $events {
			if {[info exists postcommand($event)] && [set pos [lsearch -exact $postcommand($event) $scriptName]] != -1} {
				set postcommand($event) [lreplace $postcommand($event) $pos $pos]
			}
		}

		namespace delete $ns
	}

	proc Debug {msg} {
		putlog "\[ngBot\] Games :: $msg"
	}

	proc Error {err} {
		putlog "\[ngBot\] Games Error :: $err"
	}

	############################################################################
	# Minimal Pure-Tcl JSON Decoder (no external json package required)        #
	############################################################################

	proc JsonDecode {str} {
		variable ns
		set idx 0
		set len [string length $str]
		set val [${ns}::_JsonParseValue $str $len idx 0]
		return $val
	}

	proc _JsonSkipWs {str len idxVar} {
		upvar 1 $idxVar idx
		while {$idx < $len} {
			set ch [string index $str $idx]
			if {$ch eq " " || $ch eq "\t" || $ch eq "\n" || $ch eq "\r"} {
				incr idx
			} else {
				break
			}
		}
	}

	proc _JsonParseValue {str len idxVar depth} {
		variable ns
		upvar 1 $idxVar idx
		if {$depth > 32} {
			return -code error "JSON nesting too deep"
		}
		${ns}::_JsonSkipWs $str $len idx
		if {$idx >= $len} {
			return -code error "Unexpected end of JSON"
		}
		set ch [string index $str $idx]
		switch -exact -- $ch {
			"\"" { return [${ns}::_JsonParseString $str $len idx] }
			"\x7b" { return [${ns}::_JsonParseObject $str $len idx [expr {$depth + 1}]] }
			"\[" { return [${ns}::_JsonParseArray $str $len idx [expr {$depth + 1}]] }
			"t" {
				if {[string range $str $idx [expr {$idx + 3}]] eq "true"} {
					incr idx 4
					return 1
				}
				return -code error "Invalid JSON token"
			}
			"f" {
				if {[string range $str $idx [expr {$idx + 4}]] eq "false"} {
					incr idx 5
					return 0
				}
				return -code error "Invalid JSON token"
			}
			"n" {
				if {[string range $str $idx [expr {$idx + 3}]] eq "null"} {
					incr idx 4
					return ""
				}
				return -code error "Invalid JSON token"
			}
			default {
				if {[regexp -start $idx -- {\A-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:[eE][+-]?[0-9]+)?} $str num]} {
					incr idx [string length $num]
					return $num
				}
				return -code error "Invalid JSON value at offset $idx"
			}
		}
	}

	proc _JsonParseString {str len idxVar} {
		upvar 1 $idxVar idx
		incr idx ;# skip opening quote
		set out ""
		while {$idx < $len} {
			set ch [string index $str $idx]
			if {$ch eq "\""} {
				incr idx
				return $out
			}
			if {$ch eq "\\"} {
				incr idx
				if {$idx >= $len} {
					return -code error "Unterminated JSON escape"
				}
				set esc [string index $str $idx]
				incr idx
				switch -exact -- $esc {
					"\"" { append out "\"" }
					"\\" { append out "\\" }
					"/"  { append out "/" }
					"b"  { append out "\b" }
					"f"  { append out "\f" }
					"n"  { append out "\n" }
					"r"  { append out "\r" }
					"t"  { append out "\t" }
					"u"  {
						set hex [string range $str $idx [expr {$idx + 3}]]
						if {[string length $hex] == 4 && [string is xdigit -strict $hex]} {
							scan $hex "%x" cp
							if {$cp >= 0x20} {
								append out [format "%c" $cp]
							}
							incr idx 4
						} else {
							return -code error "Invalid JSON \\u escape"
						}
					}
					default { append out $esc }
				}
			} else {
				# Fast-path scan to next quote or backslash
				set nextq [string first "\"" $str $idx]
				set nextb [string first "\\" $str $idx]
				if {$nextq == -1} {
					return -code error "Unterminated JSON string"
				}
				if {$nextb != -1 && $nextb < $nextq} {
					append out [string range $str $idx [expr {$nextb - 1}]]
					set idx $nextb
				} else {
					append out [string range $str $idx [expr {$nextq - 1}]]
					set idx [expr {$nextq + 1}]
					return $out
				}
			}
		}
		return -code error "Unterminated JSON string"
	}

	proc _JsonParseObject {str len idxVar depth} {
		variable ns
		upvar 1 $idxVar idx
		incr idx ;# skip opening brace
		set obj [dict create]
		${ns}::_JsonSkipWs $str $len idx
		if {$idx < $len && [string index $str $idx] eq "\x7d"} {
			incr idx
			return $obj
		}
		while {$idx < $len} {
			${ns}::_JsonSkipWs $str $len idx
			if {$idx >= $len || [string index $str $idx] ne "\""} {
				return -code error "Expected JSON object key"
			}
			set key [${ns}::_JsonParseString $str $len idx]
			${ns}::_JsonSkipWs $str $len idx
			if {$idx >= $len || [string index $str $idx] ne ":"} {
				return -code error "Expected ':' in JSON object"
			}
			incr idx
			set val [${ns}::_JsonParseValue $str $len idx $depth]
			dict set obj $key $val
			${ns}::_JsonSkipWs $str $len idx
			if {$idx >= $len} {
				return -code error "Unterminated JSON object"
			}
			set sep [string index $str $idx]
			if {$sep eq ","} {
				incr idx
			} elseif {$sep eq "\x7d"} {
				incr idx
				return $obj
			} else {
				return -code error "Expected ',' or closing brace in JSON object"
			}
		}
		return -code error "Unterminated JSON object"
	}

	proc _JsonParseArray {str len idxVar depth} {
		variable ns
		upvar 1 $idxVar idx
		incr idx ;# skip '['
		set arr [list]
		${ns}::_JsonSkipWs $str $len idx
		if {$idx < $len && [string index $str $idx] eq "\]"} {
			incr idx
			return $arr
		}
		while {$idx < $len} {
			set val [${ns}::_JsonParseValue $str $len idx $depth]
			lappend arr $val
			${ns}::_JsonSkipWs $str $len idx
			if {$idx >= $len} {
				return -code error "Unterminated JSON array"
			}
			set sep [string index $str $idx]
			if {$sep eq ","} {
				incr idx
			} elseif {$sep eq "\]"} {
				incr idx
				return $arr
			} else {
				return -code error "Expected ',' or '\]' in JSON array"
			}
		}
		return -code error "Unterminated JSON array"
	}

	proc DictGet {d args} {
		set cur $d
		foreach k $args {
			if {[catch {dict exists $cur $k} ok] || !$ok} {
				return ""
			}
			set cur [dict get $cur $k]
		}
		return $cur
	}

	############################################################################
	# Release Name Normalization & Platform Hint Detection                     #
	############################################################################

	proc CleanReleaseName {raw {stripGroup true}} {
		set s [string trim $raw]
		set platform ""

		# Auto-detect scene release names even when called from !game (e.g.
		# "Noble.Fates.Update.v1.0.4.9-GROUP" or "Hades-CODEX") while leaving
		# normal hyphenated titles ("Half-Life", "Spider-Man 2") intact.
		set cleanScene [string is true -strict $stripGroup]
		if {!$cleanScene && [string first " " $s] == -1 &&
		    ([regexp -- {[\._]} $s] || [regexp -- {-[A-Z0-9_]{2,}$} $s])} {
			set cleanScene 1
		}

		# Detect console/OS platform hints before stripping tags
		if {[regexp -nocase -- {(?:^|[\._\-\s])(PS5)(?:$|[\._\-\s])} $s]} {
			set platform "ps5"
		} elseif {[regexp -nocase -- {(?:^|[\._\-\s])(PS4)(?:$|[\._\-\s])} $s]} {
			set platform "ps4"
		} elseif {[regexp -nocase -- {(?:^|[\._\-\s])(NSW|SWITCH)(?:$|[\._\-\s])} $s]} {
			set platform "switch"
		} elseif {[regexp -nocase -- {(?:^|[\._\-\s])(XBSX|XBOX\.?SERIES|XSX)(?:$|[\._\-\s])} $s]} {
			set platform "xbox-series"
		} elseif {[regexp -nocase -- {(?:^|[\._\-\s])(XBOXONE|XONE|XB1)(?:$|[\._\-\s])} $s]} {
			set platform "xbox-one"
		} elseif {[regexp -nocase -- {(?:^|[\._\-\s])(XBOX360|X360)(?:$|[\._\-\s])} $s]} {
			set platform "xbox360"
		}

		# Strip trailing scene group suffix (-GROUP) on release names
		if {$cleanScene} {
			regsub -- {-[A-Za-z0-9_]+$} $s "" s
		}

		# Replace dots and underscores with spaces
		regsub -all -- {[\._]+} $s " " s

		# Trim release tags (version, update, multi-lang, platform, repack, etc.)
		# and anything trailing them on scene release names.
		# Note: in Tcl regexes, \y is word boundary (not \b, which is backspace).
		if {$cleanScene} {
			regsub -nocase -- {\s+(?:v\d+(?:\s+\d+)*[a-z]?|Build|Update|Hotfix|Crackfix|CrackOnly|Fix|DLC|Unlocker|Trainer|Patch|PROPER|REPACK|INTERNAL|READNFO|DIRFIX|NFOFIX|MULTI\d*|INCL|PS5|PS4|PS3|NSW|SWITCH|NSP|XCI|PKG|XBSX|XSX|XBOXONE|XONE|XB1|XBOX360|X360|XBOX|PC|ISO|GOG|LINUX|MACOS|OSX|RIP|DVD\d?|CD\d?|GERMAN|FRENCH|SPANISH|ITALIAN|POLISH|RUSSIAN|JAPANESE|CHINESE|KOREAN)(?:\s|$).*$} $s "" s
		}

		regsub -all -- {\s+} [string trim $s] " " s
		return [list $s $platform]
	}

	proc _NormWords {s} {
		set s [string tolower $s]
		regsub -all -- {[^a-z0-9]+} $s " " s
		set out [list]
		foreach w [split [string trim $s] " "] {
			if {$w ne ""} { lappend out $w }
		}
		return $out
	}

	proc PickBestResult {query items} {
		variable ns
		set qwords [${ns}::_NormWords $query]
		set qnorm [join $qwords " "]
		if {$qnorm eq ""} {
			return [lindex $items 0]
		}
		set qlen [llength $qwords]
		set best ""
		set bestScore -1
		foreach it $items {
			set name [${ns}::DictGet $it name]
			set nwords [${ns}::_NormWords $name]
			set nnorm [join $nwords " "]
			if {$nnorm eq ""} { continue }
			if {$nnorm eq $qnorm} {
				return $it
			}
			set matched 0
			foreach qw $qwords {
				if {[lsearch -exact $nwords $qw] != -1} {
					incr matched
				}
			}
			# Require at least half of query tokens to match (reject unrelated fuzzy hits)
			if {$matched == 0 || ($matched * 2) < $qlen} {
				continue
			}
			set extra [expr {abs([llength $nwords] - $matched)}]
			set score [expr {$matched * 100 - $extra * 5}]
			if {[string first $qnorm $nnorm] == 0} {
				incr score 50
			}
			if {$score > $bestScore} {
				set bestScore $score
				set best $it
			}
		}
		return $best
	}

	proc SanitizeText {text {maxLen 0}} {
		# Strip basic HTML tags, decode common entities, collapse whitespace
		regsub -all -- {<[^>]+>} $text " " text
		set text [string map {
			"&amp;" "&" "&quot;" "\"" "&#39;" "'" "&apos;" "'"
			"&lt;" "<" "&gt;" ">" "&nbsp;" " " "\r" " " "\n" " " "\t" " "
		} $text]
		regsub -all -- {\s+} [string trim $text] " " text
		if {$maxLen > 3 && [string length $text] > $maxLen} {
			set text "[string trimright [string range $text 0 [expr {$maxLen - 4}]]]..."
		}
		return $text
	}

	############################################################################
	# HTTP Helper (with guaranteed ::http::cleanup and optional TclCurl proxy) #
	############################################################################

	proc UrlEncode {query} {
		if {[string length [info commands ::http::quoteString]]} {
			return [::http::quoteString $query]
		} elseif {[string length [info procs ::http::mapReply]]} {
			return [::http::mapReply $query]
		}
		return [::http::formatQuery $query]
	}

	proc FetchUrl {uri} {
		variable games

		if {[string length $games(proxyhost)]} {
			set body ""
			if {[catch {
				curl::transfer -url $uri \
					-proxy "$games(proxyhost):$games(proxyport)" \
					-proxytype $games(proxytype) \
					-proxyuserpwd "$games(proxyuser):$games(proxypass)" \
					-useragent $games(useragent) \
					-bodyvar body \
					-timeoutms $games(timeout)
			} cerr]} {
				return -code error "Connection error"
			}
			return [encoding convertfrom utf-8 $body]
		}

		if {![info exists games(_http_ready)]} {
			::http::config -useragent $games(useragent)
			::http::register https 443 [list ::tls::socket -autoservername true]
			set games(_http_ready) 1
		}

		if {[catch {::http::geturl $uri -binary 1 -timeout $games(timeout)} token]} {
			return -code error "Connection error"
		}

		set st [::http::status $token]
		if {![string equal -nocase $st "ok"]} {
			::http::cleanup $token
			return -code error "Connection $st"
		}

		set ncode 200
		if {[llength [info commands ::http::ncode]]} {
			catch {set ncode [::http::ncode $token]}
		}
		set data [encoding convertfrom utf-8 [::http::data $token]]
		::http::cleanup $token

		if {$ncode >= 400} {
			return -code error "HTTP $ncode"
		}
		return $data
	}

	############################################################################
	# Steam Store API Backend (no API key required)                            #
	############################################################################

	proc LookupSteam {query} {
		variable ns
		variable games

		set enc [${ns}::UrlEncode $query]
		set searchUrl "https://store.steampowered.com/api/storesearch/?l=$games(steam_lang)&cc=$games(steam_cc)&term=$enc"
		set raw [${ns}::FetchUrl $searchUrl]
		set doc [${ns}::JsonDecode $raw]
		set items [${ns}::DictGet $doc items]
		if {[llength $items] == 0} {
			return -code error "No results found on Steam for \"$query\""
		}

		set best [${ns}::PickBestResult $query $items]
		if {$best eq ""} {
			return -code error "No relevant match found on Steam for \"$query\""
		}

		set appid [${ns}::DictGet $best id]
		if {$appid eq "" || ![string is integer -strict $appid]} {
			return -code error "No valid Steam appid for \"$query\""
		}

		set detUrl "https://store.steampowered.com/api/appdetails?l=$games(steam_lang)&cc=$games(steam_cc)&appids=$appid"
		set detRaw [${ns}::FetchUrl $detUrl]
		set detDoc [${ns}::JsonDecode $detRaw]
		set app [${ns}::DictGet $detDoc $appid]
		if {![string is true -strict [${ns}::DictGet $app success]]} {
			return -code error "Steam appdetails unavailable for appid $appid"
		}
		set d [${ns}::DictGet $app data]

		set info(title) [${ns}::DictGet $d name]
		set info(id) $appid
		set info(source) "Steam"
		set info(url) "https://store.steampowered.com/app/$appid/"
		set info(released) [${ns}::DictGet $d release_date date]

		set genreList [list]
		foreach g [${ns}::DictGet $d genres] {
			set gn [${ns}::DictGet $g description]
			if {$gn ne ""} { lappend genreList $gn }
		}
		set info(genres) [join $genreList $games(splitter)]

		set platList [list]
		if {[string is true -strict [${ns}::DictGet $d platforms windows]]} { lappend platList "Windows" }
		if {[string is true -strict [${ns}::DictGet $d platforms mac]]} { lappend platList "macOS" }
		if {[string is true -strict [${ns}::DictGet $d platforms linux]]} { lappend platList "Linux" }
		set info(platforms) [join $platList $games(splitter)]

		set info(developers) [join [${ns}::DictGet $d developers] $games(splitter)]
		set info(publishers) [join [${ns}::DictGet $d publishers] $games(splitter)]
		set info(metacritic) [${ns}::DictGet $d metacritic score]
		set info(rating) ""
		if {[string is true -strict [${ns}::DictGet $d is_free]]} {
			set info(price) "Free"
		} else {
			set info(price) [${ns}::DictGet $d price_overview final_formatted]
		}
		set info(esrb) ""
		set info(description) [${ns}::SanitizeText [${ns}::DictGet $d short_description] $games(max_desc)]

		return [array get info]
	}

	############################################################################
	# RAWG API Backend (optional, multi-platform, requires rawg_apikey)        #
	############################################################################

	proc RawgPlatformId {platform} {
		switch -exact -- $platform {
			"ps5"         { return 187 }
			"ps4"         { return 18 }
			"switch"      { return 7 }
			"xbox-series" { return 186 }
			"xbox-one"    { return 1 }
			"xbox360"     { return 14 }
			default       { return "" }
		}
	}

	proc LookupRawg {query {platform ""}} {
		variable ns
		variable games

		if {$games(rawg_apikey) eq ""} {
			return -code error "RAWG API key not configured"
		}

		set enc [${ns}::UrlEncode $query]
		set keyEnc [${ns}::UrlEncode $games(rawg_apikey)]
		set searchUrl "https://api.rawg.io/api/games?key=$keyEnc&page_size=5&search=$enc"
		set pid [${ns}::RawgPlatformId $platform]
		if {$pid ne ""} {
			append searchUrl "&platforms=$pid"
		}

		set raw [${ns}::FetchUrl $searchUrl]
		set doc [${ns}::JsonDecode $raw]
		set results [${ns}::DictGet $doc results]
		if {[llength $results] == 0} {
			return -code error "No results found on RAWG for \"$query\""
		}

		set best [${ns}::PickBestResult $query $results]
		if {$best eq ""} {
			return -code error "No relevant match found on RAWG for \"$query\""
		}

		set gid [${ns}::DictGet $best id]
		if {$gid eq "" || ![string is integer -strict $gid]} {
			return -code error "No valid RAWG game id for \"$query\""
		}

		set detUrl "https://api.rawg.io/api/games/$gid?key=$keyEnc"
		set detRaw [${ns}::FetchUrl $detUrl]
		set d [${ns}::JsonDecode $detRaw]

		set slug [${ns}::DictGet $d slug]
		set info(title) [${ns}::DictGet $d name]
		set info(id) $gid
		set info(source) "RAWG"
		set info(url) [expr {$slug ne "" ? "https://rawg.io/games/$slug" : "https://rawg.io/games/$gid"}]
		set info(released) [${ns}::DictGet $d released]

		set genreList [list]
		foreach g [${ns}::DictGet $d genres] {
			set gn [${ns}::DictGet $g name]
			if {$gn ne ""} { lappend genreList $gn }
		}
		set info(genres) [join $genreList $games(splitter)]

		set platList [list]
		foreach p [${ns}::DictGet $d platforms] {
			set pn [${ns}::DictGet $p platform name]
			if {$pn ne ""} { lappend platList $pn }
		}
		set info(platforms) [join $platList $games(splitter)]

		set devList [list]
		foreach dv [${ns}::DictGet $d developers] {
			set dn [${ns}::DictGet $dv name]
			if {$dn ne ""} { lappend devList $dn }
		}
		set info(developers) [join $devList $games(splitter)]

		set pubList [list]
		foreach pb [${ns}::DictGet $d publishers] {
			set pbn [${ns}::DictGet $pb name]
			if {$pbn ne ""} { lappend pubList $pbn }
		}
		set info(publishers) [join $pubList $games(splitter)]

		set info(metacritic) [${ns}::DictGet $d metacritic]
		set rating [${ns}::DictGet $d rating]
		set info(rating) [expr {([string is double -strict $rating] && $rating > 0) ? [format "%.1f/5" $rating] : ""}]
		set info(price) ""
		set info(esrb) [${ns}::DictGet $d esrb_rating name]
		set info(description) [${ns}::SanitizeText [${ns}::DictGet $d description_raw] $games(max_desc)]

		return [array get info]
	}

	############################################################################
	# Unified Lookup (with Provider Selection & Bounded TTL Cache)             #
	############################################################################

	proc LookupGame {query {platform ""}} {
		variable ns
		variable games
		variable cache
		variable cacheOrder

		set ckey "[string tolower $games(provider)]|[string tolower $platform]|[string tolower $query]"
		set now [clock seconds]
		if {$games(cache_ttl) > 0 && [info exists cache($ckey)]} {
			foreach {exp cached} $cache($ckey) break
			if {$now < $exp} {
				return $cached
			}
			unset cache($ckey)
		}

		set prov [string tolower $games(provider)]
		set order [list]
		switch -exact -- $prov {
			"steam" { set order [list steam] }
			"rawg"  { set order [list rawg] }
			default {
				if {$platform ne "" && $games(rawg_apikey) ne ""} {
					set order [list rawg steam]
				} elseif {$games(rawg_apikey) ne ""} {
					set order [list steam rawg]
				} else {
					set order [list steam]
				}
			}
		}

		set lastErr "No results found for \"$query\""
		set res ""
		set found 0
		foreach p $order {
			if {$p eq "steam"} {
				set rc [catch {${ns}::LookupSteam $query} res]
			} else {
				set rc [catch {${ns}::LookupRawg $query $platform} res]
			}
			if {$rc == 0} {
				set found 1
				break
			}
			set lastErr $res
		}

		if {!$found} {
			return -code error $lastErr
		}

		if {$games(cache_ttl) > 0} {
			set cache($ckey) [list [expr {$now + $games(cache_ttl)}] $res]
			lappend cacheOrder $ckey
			while {[llength $cacheOrder] > $games(cache_max)} {
				set oldest [lindex $cacheOrder 0]
				set cacheOrder [lrange $cacheOrder 1 end]
				if {$oldest ne $ckey && [info exists cache($oldest)]} {
					unset cache($oldest)
				}
			}
		}
		return $res
	}

	proc FindInfo {string logData {stripGroup true}} {
		variable ns
		variable output_order

		foreach {query platform} [${ns}::CleanReleaseName $string $stripGroup] break
		if {$query eq ""} {
			return -code error "Unable to parse game title from \"$string\""
		}

		array set info [${ns}::LookupGame $query $platform]

		foreach key $output_order {
			if {![info exists info($key)]} {
				set info($key) ""
			}
			lappend logData $info($key)
		}
		return $logData
	}

	############################################################################
	# IRC Trigger (!game) & ngBot Event Hook (NEWDIR / PRE)                    #
	############################################################################

	proc Trigger {args} {
		variable ns
		variable np
		variable games

		if {[llength $args] == 5} {
			${np}::checkchan [lindex $args 0] [lindex $args 3]
			set trigger $games(ctrigger)
			set target [lindex $args 3]
			set text [lindex $args 4]
		} else {
			set trigger $games(ptrigger)
			set target [lindex $args 0]
			set text [lindex $args 3]
		}

		if {[string equal [string trim $text] ""]} {
			${np}::sndone $target "Games Syntax :: $trigger <game title> (eg: $trigger Cyberpunk 2077)"
			return 1
		}

		if {[catch {${ns}::FindInfo $text [list] false} logData] != 0} {
			${np}::sndone $target "Games Error :: $logData"
			return 0
		}

		${np}::sndone $target [${np}::ng_format "GAMES-MSG" "none" $logData]
		return 1
	}

	proc LogEvent {event section logData} {
		variable ns
		variable np
		variable games

		if {[string compare -nocase $event "NEWDIR"] == 0} {
			set target "GAMES"
			set release [lindex $logData 0]
		} else {
			set target "GAMES-PRE"
			if {![info exists games(pre-regexp)] || ![info exists games(pre-path)]} {
				${ns}::Error "Your pre-regexp or pre-path variables are not set"
				return 0
			}
			if {[catch {regexp -inline -nocase -- $games(pre-regexp) $logData} match] != 0} {
				${ns}::Error $match
				return 0
			}
			if {[set cookies [regexp -inline -all -- {%([0-9]+)} $games(pre-path)]] eq ""} {
				${ns}::Error "Your pre-path contains no valid cookies"
				return 0
			}
			set release $games(pre-path)
			foreach {cookie number} $cookies {
				set release [string map [list $cookie [lindex $match $number]] $release]
			}
		}

		foreach ignore [split $games(ignore_dirs) " "] {
			if {[string match -nocase $ignore [file tail $release]]} {
				return 1
			}
		}

		foreach path $games(sections) {
			if {[string match -nocase "$path*" $release]} {
				set logLen [llength $logData]
				if {[catch {${ns}::FindInfo [file tail $release] $logData true} logData] != 0} {
					${ns}::Error "$logData. ($release)"
					return 0
				}
				set empty 1
				foreach piece [lrange $logData $logLen end] {
					if {$piece ne ""} {
						set empty 0
						break
					}
				}
				if {!$empty || [string is true -strict $games(announce-empty)]} {
					${np}::sndall $target $section [${np}::ng_format $target $section $logData]
				}
				break
			}
		}
		return 1
	}
}

if {[string equal "" $::ngBot::plugin::Games::np]} {
	::ngBot::plugin::Games::init
}
