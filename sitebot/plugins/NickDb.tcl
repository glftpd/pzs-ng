#################################################################################
# ngBot - NickDb Plug-in                                                        #
#################################################################################
#
# Description:
# - Keeps track of IRC nick names and their corresponding FTP user name.
# - Remember, this module is only effective if the channel is invite-only.
# - A nick is forgotten once its user shares no channel with the bot, as
#   someone else can take it from then on. The next invite adds it again.
# - Thanks to compieter for the idea.
#
# Installation:
# 1. Compile and install the SQLite v3 Tcl binding:
#    http://www.sqlite.org/download.html
#
#    tar zxf sqlite-3.x.x.tar.gz
#    cd sqlite-3.x.x
#    mkdir bld
#    cd bld
#    ../configure
#    Users may have to specify the path to tclConfig.sh:
#    ../configure --with-tcl=/usr/local/lib/tcl8.4/
#    make
#    make install
#
# 2. Edit the configuration options below.
#
# 3. Add the following to your eggdrop.conf:
#    source pzs-ng/plugins/NickDb.tcl
#
# 4. Make sure the bot has read/write access to the pzs-ng/plugins/ directory.
#
# 5. Rehash or restart your eggdrop for the changes to take effect.
#
#################################################################################

namespace eval ::ngBot::plugin::NickDb {
    variable ns [namespace current]
    variable np [namespace qualifiers [namespace parent]]

    ## Config Settings ###############################
    ##
    ## Change host masks of users on invite.
    ## The eggdrop must be an IRCOp on an UnrealIRCd (or CHGHOST compatible) daemon.
    variable hostChange True
    ##
    ## Host mask format, cookies: %(user) and %(group).
    variable hostFormat "%(user).Users.PZS-NG.com"
    ##
    ## Exempt users from the host change (uses glFTPd-style permissions).
    variable hostExempt "=STAFF =SiTEOPS 1"
    ##
    ## Path to the Tcl binding for SQLite v3.1.
    variable libSQLite "/usr/local/lib/tcl8.4/sqlite3/libtclsqlite3.so"
    ##
    ##################################################

    namespace export GetFtpUser GetIrcUser
    variable filePath   [file join [file dirname [info script]] "Nicks.db"]
    variable scriptName [namespace current]::InviteEvent
    #bind evnt -|- prerehash [namespace current]::deinit
    bind nick -|- "*" [namespace current]::NickChange
    bind sign -|- "*" [namespace current]::Quit
    bind part -|- "*" [namespace current]::Part
    bind kick -|- "*" [namespace current]::Kick

    interp alias {} IsTrue {} string is true -strict
    interp alias {} IsFalse {} string is false -strict

    ####
    # NickDb::Init
    #
    # Called on initialization; opens the database and
    # registers the event handler.
    #
    proc init {args} {
        variable np
        variable filePath
        variable libSQLite
        variable scriptName
        variable ${np}::postcommand

        ## Load the Tcl SQLite library.
        if {[catch {load $libSQLite Tclsqlite3} errorMsg]} {
            putlog "\[ngBot\] NickDb Error :: $errorMsg"
            return -code -1
        }

        ## The event handler will only be registered if the SQLite
        ## database is opened successfully.
        if {[catch {sqlite3 db $filePath} errorMsg]} {
            putlog "\[ngBot\] NickDb Error :: Unable to open database \"$filePath\" - $errorMsg"
            return -code -1
        }

        ## Create the Ftp table and case-insensitive index on ircUser
        if {![db eval {SELECT count(*) FROM sqlite_master WHERE name='UserNames' AND type='table'}]} {
            db eval {CREATE TABLE UserNames (time INT, ircUser TEXT, ftpUser TEXT UNIQUE)}
        }
        db eval {CREATE INDEX IF NOT EXISTS idx_usernames_ircuser ON UserNames (ircUser COLLATE NOCASE)}
        catch {db eval {PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL}}
        db function StrCaseEq {string equal -nocase}

        ## Register the event handler.
        lappend postcommand(INVITEUSER) $scriptName

        return
    }

    ####
    # NickDb::DeInit
    #
    # Called on rehash; closes the database and
    # unregisters the event handler.
    #
    proc deinit {args} {
        variable np
        variable ${np}::postcommand
        variable scriptName

        ## Close the SQLite database in case we're being unloaded.
        catch {db close}

        ## Remove the script event from postcommand.
        if {[info exists postcommand(INVITEUSER)] && [set pos [lsearch -exact $postcommand(INVITEUSER) $scriptName]] !=  -1} {
            set postcommand(INVITEUSER) [lreplace $postcommand(INVITEUSER) $pos $pos]
        }

        #catch {unbind evnt -|- prerehash [namespace current]::deinit}
        catch {unbind nick -|- "*" [namespace current]::NickChange}
        catch {unbind sign -|- "*" [namespace current]::Quit}
        catch {unbind part -|- "*" [namespace current]::Part}
        catch {unbind kick -|- "*" [namespace current]::Kick}

        namespace delete [namespace current]
        return
    }

    ####
    # NickDb::StripName
    #
    # Strips illegal characters from IRC user names.
    #
    proc StripName {name} {
        return [regsub -all {[^\w\[\]\{\}\-\`\^\\]+} $name {}]
    }

    ####
    # NickDb::InviteEvent
    #
    # Called by the sitebot's event handler on
    # the "INVITEUSER" event.
    #
    proc InviteEvent {event ircUser ftpUser ftpGroup ftpFlags} {
        variable np
        variable hostChange
        variable hostExempt
        variable hostFormat
        if {![string equal "INVITEUSER" $event]} {return 1}

        if {[IsTrue $hostChange] && ![${np}::rightscheck $hostExempt $ftpUser $ftpGroup $ftpFlags]} {
            ## glFTPD allows characters in user names which are not allowed on IRC.
            set stripUser [StripName $ftpUser]
            set stripGroup [StripName $ftpGroup]

            ## Change the user's host.
            set host [string map [list %(user) $stripUser %(group) $stripGroup] $hostFormat]
            putquick "CHGHOST $ircUser :$host"
        }

        ## Update the user name database.
        set time [clock seconds]
        db eval {INSERT OR REPLACE INTO UserNames (time,ircUser,ftpUser) values($time,$ircUser,$ftpUser)}

        return 1
    }

    ####
    # NickDb::NickChange
    #
    # Update the ircNick column when a user changes their nickname.
    #
    proc NickChange {nick host handle channel newNick} {
        if {[db exists {SELECT 1 FROM UserNames WHERE ircUser=$nick COLLATE NOCASE}]} {
            db eval {UPDATE UserNames SET ircUser=$newNick WHERE ircUser=$nick COLLATE NOCASE}
        }
        return
    }

    ####
    # NickDb::Quit, NickDb::Part, NickDb::Kick
    #
    # Forget a nick when its user is gone.
    #
    proc Quit {nick host handle channel {reason ""}} {
        if {[db exists {SELECT 1 FROM UserNames WHERE ircUser=$nick COLLATE NOCASE}]} {
            db eval {DELETE FROM UserNames WHERE ircUser=$nick COLLATE NOCASE}
        }
        return
    }

    proc Part {nick host handle channel {reason ""}} {
        ## The user still counts as being on $channel here.
        foreach chan [channels] {
            if {![string equal -nocase $chan $channel] && [onchan $nick $chan]} {return}
        }
        Quit $nick $host $handle $channel
        return
    }

    proc Kick {nick host handle channel target reason} {
        Part $target "" "" $channel
        return
    }

    ####
    # NickDb::GetIrcUser
    #
    # Retrieve the IRC user name for the specified FTP user. If
    # no matches are found, an empty string is returned.
    #
    proc GetIrcUser {ftpUser} {
        ## Since the ftpUser column is unique, the query is simplier.
        ## "db eval" returns a list; lindex gives back names such as "[foo]" unquoted.
        return [lindex [db eval {SELECT ircUser FROM UserNames WHERE ftpUser=$ftpUser}] 0]
    }

    ####
    # NickDb::GetFtpUser
    #
    # Retrieve the FTP user name for the specified IRC user. If
    # no matches are found, an empty string is returned.
    #
    proc GetFtpUser {ircUser} {
        ## IRC user names are case-insensitive.
        return [lindex [db eval {SELECT ftpUser FROM UserNames WHERE ircUser=$ircUser COLLATE NOCASE ORDER BY time DESC LIMIT 1}] 0]
    }
}