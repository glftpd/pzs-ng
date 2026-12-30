################################################################################
# ngBot - AutoIRCFlag Gives users an IRC flag depending on their flags         #
################################################################################
#
# Author: Pee
# mod by: Sked
# 
# Description:
# - Based on Whois.tcl by Compieter & E-Liquid
# - Will give a defined IRC flag to ppl depending on their flags
# - Only acts on people who join shortly after an invite (!invite or
#   SITE INVITE). The nick alone proves nothing, and the host can't be
#   compared: vhosts and CHGHOST change it between the invite and the join.
#
# Installation:
# 1. You need to have NickDb.tcl loaded.
#
# 2. Add the following to your eggdrop.conf:
#    source pzs-ng/plugins/AutoIRCFlag.tcl
#
# Now redundant as already present
# 3. Add the following lines to your ngBot.conf:
#    set variables(WHOIS)   "%msg"
#    set redirect(WHOIS)    $staffchan
#    set disable(WHOIS)     0
#
#    Add "WHOIS" at the end of your msgtypes(DEFAULT) line.
#
#    Add the following line to your theme file:
#    announce.WHOIS = "%b{[WHOIS]} %msg"
#
# 4. Rehash or restart your eggdrop for the changes to take effect.
#
################################################################################

namespace eval ::ngBot::plugin::AutoIRCFlag {
    variable ns [namespace current]
    variable np [namespace qualifiers [namespace parent]]
    variable perms

    ## Config Settings ###############################
    ##
    ## Permissions! Who get's which flags in chan?
    ## Format: IRCFLAG "SITEFLAG =GROUPNAME -USERNAME"
    ##  with IRCFLAG the mode used on the ircd (ie o, v, h ...)
    ## Leave the default to op siteops (flag 1) and users with flag +A
    ##  and give normal users (flag 3) voice
    ## Keep !6 first: SITE DELUSER only adds flag 6, the others stay.
    array set perms {
      o "!6 1 A"
      v "!6 3"
    }
    ##
    ## Seconds after an invite in which a join gets its flags. Someone who
    ##  joins later needs a new invite.
    ## 0 trusts any known nick at any time, as older versions did. That is
    ##  NOT safe: whoever takes an op's nick and gets in is opped.
    variable inviteTime 120
    ##################################################

    variable scriptName [namespace current]::InviteEvent
    ## invited(nick) = {time ftpUser}
    variable invited
    array set invited {}

    ####
    # AutoIRCFlag::Init
    #
    # Called on initialization; registers the event handler. Yeah, nothing fancy.
    #
    proc init {args} {
        variable np
        variable scriptName
        variable ${np}::postcommand

        if {![namespace exists [namespace parent]::NickDb]} {
            putlog "\[ngBot\] AutoIRCFlag Error :: Unable to find NickDb plugin."
            return -code -1
        }

        namespace import [namespace parent]::NickDb::*

        ## Bind event callbacks.
        bind join -|- * [namespace current]::GiveIRCFlag
        bind nick -|- * [namespace current]::NickChange
        bind sign -|- * [namespace current]::Quit
        lappend postcommand(INVITEUSER) $scriptName
    }

    ####
    # AutoIRCFlag::DeInit
    #
    # Called on rehash; unregisters the event handler.
    #
    proc deinit {args} {
        variable np
        variable scriptName
        variable ${np}::postcommand

        if {[info exists postcommand(INVITEUSER)] && [set pos [lsearch -exact $postcommand(INVITEUSER) $scriptName]] != -1} {
            set postcommand(INVITEUSER) [lreplace $postcommand(INVITEUSER) $pos $pos]
        }

        catch {unbind join -|- * [namespace current]::GiveIRCFlag}
        catch {unbind nick -|- * [namespace current]::NickChange}
        catch {unbind sign -|- * [namespace current]::Quit}

        namespace delete [namespace current]
    }

    ####
    # AutoIRCFlag::InviteEvent
    #
    # Called by the sitebot on the "INVITEUSER" event; remembers who was
    # invited, and for which FTP user.
    #
    proc InviteEvent {event ircUser ftpUser ftpGroup ftpFlags} {
        variable invited
        variable inviteTime

        set now [clock seconds]
        foreach {nick entry} [array get invited] {
            if {$now - [lindex $entry 0] > $inviteTime} { unset invited($nick) }
        }
        set invited([string tolower $ircUser]) [list $now $ftpUser]
        return 1
    }

    ####
    # AutoIRCFlag::NickChange
    #
    # The invite belongs to the person, not to the nick they left behind.
    #
    proc NickChange {nick host handle channel newNick} {
        variable invited

        set nick [string tolower $nick]
        ## Runs once per shared channel; only the first call finds the entry.
        if {[info exists invited($nick)]} {
            set entry $invited($nick)
            unset invited($nick)
            set invited([string tolower $newNick]) $entry
        }
        return
    }

    ####
    # AutoIRCFlag::Quit
    #
    # Whoever takes the nick next was not invited.
    #
    proc Quit {nick host handle channel reason} {
        variable invited
        catch {unset invited([string tolower $nick])}
        return
    }

    ####
    # AutoIRCFlag::InvitedUser
    #
    # Returns the FTP user a nick was invited for, or an empty string if
    # there was no invite in the last $inviteTime seconds.
    #
    proc InvitedUser {nick} {
        variable invited
        variable inviteTime

        set nick [string tolower $nick]
        if {![info exists invited($nick)]} { return "" }
        foreach {time ftpUser} $invited($nick) {break}
        if {[clock seconds] - $time > $inviteTime} { return "" }
        return $ftpUser
    }

    ####
    # AutoIRCFlag::GetInfo
    #
    # gets $group and $flags from the userfile
    #
    proc GetInfo {ftpUser groupVar flagsVar} {
        variable np
        variable ${np}::location
        upvar $groupVar group $flagsVar flags

        set file "$location(USERS)/$ftpUser"
        # Linux will give an error if you open a directory and try to read from it.
        if {![file isfile $file]} {
            putlog "\[ngBot\] AutoIRCFlag Error :: Invalid user file for \"$ftpUser\" ($file)."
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
            return 1
        } else {
            putlog "\[ngBot\] AutoIRCFlag Error :: Unable to open user file for \"$ftpUser\" ($error)."
            return 0
        }
    }

    ####
    # AutoIRCFlag::GiveIRCFlag
    #
    # Give IRC users an IRC flag depending on their site flags
    #
    proc GiveIRCFlag {nick host handle channel} {
        variable ns
        variable np
        variable perms
        variable inviteTime

        if {$inviteTime > 0} {
            set ftpUser [${ns}::InvitedUser $nick]
        } else {
            set ftpUser [${ns}::GetFtpUser $nick]
        }
        if {$ftpUser == ""} { return }

        if {[${ns}::GetInfo $ftpUser group flags]} {
            foreach mode [array names perms] {
                if {[${np}::rightscheck $perms($mode) $ftpUser $group $flags]} {
                    pushmode $channel +$mode $nick
                    putlog "\[ngBot\] AutoIRCFlag :: Gave +$mode to $nick ($ftpUser) in $channel"
                }
            }
        }
    }
}
