#!/bin/bash
# psxc-imdb: text from IMDb and release names is data, never part of a sed command.
. "$TESTDIR/lib.sh"
P="$TREE/scripts/psxc-imdb"
cd "$WORK" || exit 1
EVIL='x^e;#%e;#/e;# & back\slash `tick`'

# the MYOWN loop as shipped, from the pair list to the end of the for loop
sed -n '/^ *MYOWNPAIRS=/,/^ *done$/p' "$P/main/psxc-imdb.sh" > loop.sh
grep -q 'MYOWNFORMAT1=' loop.sh || _no "MYOWN loop found in psxc-imdb.sh"
render() { ( . "$P/main/psxc-imdb-lib.sh"; NEWLINE="\\\\n"; BOLD="*"; MYOWNEMPTY="NA"; MYOWNFORMAT="$1"
	TITLENAME="$2" PLOTCLEAN="$3"; . ./loop.sh; printf '%s' "$MYOWNFORMAT1" ) 2>&1; }
want() { if [ "$2" = "$3" ]; then _ok "$1"; else _no "$1" "got {$2} want {$3}"; fi; }

want "a normal title and plot render" "$(render '%bold%imdbname%bold%newline%imdbplot (%imdbvotes)' 'Tom & Jerry' 'A cat.')" '*Tom & Jerry*\nA cat. (NA)'
want "sed characters in IMDb text are kept" "$(render '%imdbname|%imdbplot' "$EVIL" 'a ^ b')" "$EVIL|a ^ b"
render 'echo %imdbname' 'x >pwned^e;#' p >/dev/null
[ ! -e pwned ] && _ok "IMDb text isn't run as a command" || _no "IMDb text isn't run as a command"

# the nuker's warning message
grep 'NUKE_WARN_MSG=.*s%RELNAME' "$P/addons/psxc-imdb-nuker.sh" > warn.sh
out=$( ( . "$P/main/psxc-imdb-lib.sh"; NUKE_WARN_MSG='RELNAME: REASON (MOVIENAME)'; IMDBDIRNAME='Rel-GRP'
	NUKE_REASON="100% bad"; IMDBNAME="$EVIL"; BOLD=; . ./warn.sh; printf '%s' "$NUKE_WARN_MSG" ) 2>&1 )
want "the nuke warning keeps sed characters" "$out" "Rel-GRP: 100% bad ($EVIL)"

# symlink-maker cleanup
sed -n '/^proc_cleanup() {/,/^}/p;/^proc_cleanup_single() {/,/^}/p' "$P/addons/psxc-symlink-maker.sh" > clean.sh
mkdir -p Genre/Action rel; echo keep > Genre/Action/file; ln -s ../../gone Genre/Action/Dead; ln -s ../../rel Genre/Action/Live
( . ./clean.sh; proc_cleanup_single "$WORK/Genre/" ) 2>/dev/null
[ ! -L Genre/Action/Dead ] && [ -L Genre/Action/Live ] && _ok "cleanup removes dead links only" || _no "cleanup removes dead links only"
[ -f Genre/Action/file ] && _ok "cleanup keeps a regular file" || _no "cleanup keeps a regular file"
summary
