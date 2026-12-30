#!/bin/bash
# ZIP release: integrity check, file_id.diz disk count, banned member removal.
. "$TESTDIR/lib.sh"
command -v zip >/dev/null && command -v unzip >/dev/null || { skip "zip/unzip not installed"; summary; exit 0; }

printf '*.crc\n' > "$WORK/ftp-data/misc/banned_filelist.txt"
d=$(mkrel test Zip.Release-GRP)
src=$(mktemp -d -p "$WORK")
( cd "$src" && printf 'Zip Release\n[01/03]\n' > file_id.diz && echo data > good.txt \
  && echo banned > sfv.crc && echo evil > ./-Ofoo.crc \
  && zip -q "$d/zr.zip" file_id.diz good.txt sfv.crc ./-Ofoo.crc )
echo victim > "$d/foo.crc"	# what "zip -O foo.crc" would overwrite
upload "$d" zr.zip >"$WORK/o1" 2>&1; rc=$?
ok "[ $rc -eq 0 ]" "valid zip accepted"
ok "grep -qi 'ZiP integrity: oK' '$WORK/o1'" "zip integrity reported ok"
ok "[ -f '$d/file_id.diz' ]" "file_id.diz extracted"
ok "grep -q '1/3' '$WORK/o1'" "disk count read from file_id.diz (1/3)"
ok "! unzip -l '$d/zr.zip' | grep -q 'sfv.crc'" "banned member removed from the zip"
ok "! unzip -l '$d/zr.zip' | grep -q -- '-Ofoo.crc'" "banned member named like an option removed"
ok "unzip -l '$d/zr.zip' | grep -q 'good.txt'" "allowed member kept"
ok "[ \"\$(cat '$d/foo.crc')\" = victim ]" "member name not parsed as a zip option (foo.crc untouched)"

echo "not a zip" > "$d/zr2.zip"
upload "$d" zr2.zip >"$WORK/o2" 2>&1; rc=$?
ok "[ $rc -ne 0 ]" "corrupt zip rejected"

# symlinks inside a zip must not be extracted as file_id.diz or *.nfo
dsym=$(mkrel incoming/0day Zip.Symlink-GRP)
echo "secret" > "$WORK/zip_secret.txt"; chmod 0600 "$WORK/zip_secret.txt"
src2=$(mktemp -d -p "$WORK")
( cd "$src2" && ln -s "$WORK/zip_secret.txt" file_id.diz && ln -s "$WORK/zip_secret.txt" evil.nfo \
  && echo ok > good.txt && zip -q --symlinks "$dsym/sym.zip" file_id.diz evil.nfo good.txt )
upload "$dsym" sym.zip >"$WORK/o3" 2>&1; rc=$?
ok "[ $rc -eq 0 ]" "zip containing symlinks processed cleanly"
ok "[ ! -e '$dsym/file_id.diz' ] && [ ! -L '$dsym/file_id.diz' ]" "symlink file_id.diz not left in release dir"
ok "[ ! -e '$dsym/evil.nfo' ] && [ ! -L '$dsym/evil.nfo' ]" "symlink evil.nfo not left in release dir"
ok "[ \"\$(stat -c '%a' '$WORK/zip_secret.txt')\" = 600 ]" "symlink target permissions untouched"

# a zip whose own name starts with -
dd=$(mkrel test Zip.Dash-GRP); src3=$(mktemp -d -p "$WORK")
( cd "$src3" && printf 'Dash\n[01/03]\n' > FILE_ID.DIZ && echo banned > sfv.crc && echo info > ./-Info.NFO \
  && zip -q "$dd/-foo.zip" -- FILE_ID.DIZ sfv.crc -Info.NFO )
upload "$dd" -foo.zip >"$WORK/o4" 2>&1; rc=$?
ok "[ $rc -eq 0 ]" "zip named like an option accepted"
ok "! unzip -l '$dd/-foo.zip' | grep -q 'sfv.crc'" "banned member removed from a zip named like an option"
ok "[ -f '$dd/file_id.diz' ] && grep -q '1/3' '$WORK/o4'" "upper-case FILE_ID.DIZ extracted and read"

# nfoextract.sh has /bin/unzip hard-coded
if [ -x /bin/unzip ]; then
	de=$(mktemp -d -p "$WORK"); cp "$dd/-foo.zip" "$de/"
	( cd "$de" && bash "$TREE/scripts/nfoextract/nfoextract.sh" ) >"$WORK/o5" 2>&1
	ok "[ \"\$(cat '$de/-info.nfo')\" = info ] && [ -s '$de/file_id.diz' ]" "nfoextract handles zip and nfo names starting with -"
	echo x > "$de/-a.r00"; echo '-a.r00 00000000' > "$de/-a.sfv"
	( cd "$de" && sed 's/^debug=0/debug=1/' "$TREE/scripts/nfoextract/nfoextract.sh" | bash ) >"$WORK/o6" 2>&1
	ok "[ -e '$de/.files_uploaded_1' ]" "nfoextract debug mode reads an sfv starting with -"
else skip "nfoextract: no /bin/unzip"; fi
summary
