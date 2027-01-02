#!/bin/bash
# Unit regressions for the memory-safety fixes that a whole upload can't easily reach
# (oversized files, non-default options, error paths), run under ASan/UBSan.
. "$TESTDIR/lib.sh"

link_harness "$TESTDIR/fixtures/h_units.c" "$WORK/h_units" -Dmark_file_as_bad=TRUE -Dmessage_store_in_mirror=TRUE -Wl,--wrap=update_lock \
	|| { summary; exit 0; }
cd "$(mktemp -d -p "$WORK")"
unit(){ noasan "$2" "$WORK/h_units" "$1" ${3:-}; }

unit racers    "convert()/sortstats(): 60 racers stay inside output[] and the racer lists"
unit sfv4g     "readsfv_ffile(): a >4 GiB second sfv is refused, not overflowed"
unit diz       "read_diz(): a 4096-byte file_id.diz stays inside its buffer"
unit bitrate   "header_bitrate(): reserved bitrate index has no table entry"
unit markbad   "mark_as_bad(): a 252-byte name can't overflow newname (mark_file_as_bad on)"
unit getstats  "get_stats(): a userfile starting with an empty line" "$USERFILES"
unit sfvdata   "get_first_filename_from_sfvdata(): an empty sfvdata file"
unit missing   "create_missing(): no crash when the marker can't be created"
unit matchpath "matchpath(): a path list starting with a space"
unit writetop  "writetop(): the group toplist outgrows its first buffer"
unit lenient   "lenient_compare(): . and _ match in either name"
unit unpad     "unpad(): an empty ID3 field"
unit convrange "convert(): reverse range wider than the list, trailing %"
unit banned    "filebanned_match(): CRLF list, last line without newline"
unit dirname   "extractDirname(): root-level path"
unit mirror    "complete(): preexisting .message replaced by mirror symlink (message_store_in_mirror on)"
unit convpct   "convert(): %p never rounds to 100% while files are missing"
unit convbytes "convert()/convert_group(): %b preserves 64-bit byte counts"
unit convhsize "convert()/convert_user()/convert_group(): %! auto-scales B/KB/MB/GB/TB"
unit convhspeed "convert()/convert_user()/convert_group(): %+ auto-scales the speed"
unit unzipok   "unzip_status_ok(): allow_error2_in_unzip checks unzip exit code, not errno"
unit avihard   "avinfo(): 0xffffffff chunk wrap, zero dwScale/height, and fd leak checks"
unit mkvmp4    "avinfo(): MKV/MP4 metadata extraction and malformed input hardening"
unit audioext  "get_audio_info(): native FLAC, Ogg Vorbis/Opus, M4A metadata, symlink and leak hardening"
unit mp3hard   "get_audio_header_start()/get_mpeg_audio_info(): short ID3v2, bad synchsafe, truncated Xing"
unit indexfile "create_indexfile(): heap allocation and qsort avoid stack/VLA overflow"
unit racedataio "verify_racedata()/remove_from_race()/writerace()/readrace(): buffered I/O and no-op skip"
unit sfvlookup "readsfv()/delete_sfv()/testfiles(): linear lookup, case-insensitive unlink, and missing compaction"
summary
