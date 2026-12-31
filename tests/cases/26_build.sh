#!/bin/bash
# Regressions for configure flags, POSIX /bin/sh compatibility, FLAC_LIBS isolation,
# make strip, and make install/uninstall across build modes.
. "$TESTDIR/lib.sh"

plain="$WORK/$MODE"

# 1. LDFLAGS must not carry -lFLAC; FLAC_LIBS carries it at most once
ok "! grep -q '^LDFLAGS=.*-lFLAC' '$plain/zipscript/src/Makefile'" "zipscript/src/Makefile LDFLAGS does not contain -lFLAC"
ok "! grep -q '^LDFLAGS=.*-lFLAC' '$plain/sitebot/src/Makefile'" "sitebot/src/Makefile LDFLAGS does not contain -lFLAC"
if grep -q -- '-DHAVE_FLAC_HEADERS' "$plain/zipscript/src/Makefile"; then
	ok "[ \"\$(sed -n 's/^FLAC_LIBS=//p' '$plain/zipscript/src/Makefile')\" = '-lFLAC' ]" "FLAC_LIBS contains -lFLAC exactly once"
fi

# 2. make strip, make install, and make uninstall on a copy of the plain build
bt="$WORK/btest-$MODE"
rm -rf "$bt"
cp -a "$plain" "$bt"
# Rewrite baked prefix to $bt/inst so install/uninstall stay inside the temp copy
inst="$bt/inst"
mkdir -p "$inst/bin" "$inst/ftp-data/misc" "$inst/ftp-data/logs"
old_prefix=$(sed -n 's/^prefix=//p' "$bt/Makefile")
for mf in "$bt/Makefile" "$bt/zipscript/src/Makefile" "$bt/sitewho/Makefile" "$bt/sitebot/src/Makefile"; do
	sed -i "s|^prefix=$old_prefix\$|prefix=$inst|" "$mf"
done

( cd "$bt" && make strip ) >"$WORK/_out" 2>&1; rc=$?
ok "[ $rc -eq 0 ]" "make strip succeeds in $MODE mode"

( cd "$bt" && make install ) >"$WORK/_out" 2>&1; rc=$?
ok "[ $rc -eq 0 ] && [ -x '$inst/bin/zipscript-c' ] && [ -x '$inst/bin/dl_speedtest' ]" "make install succeeds in $MODE mode"

( cd "$bt" && make uninstall ) >"$WORK/_out" 2>&1; rc=$?
left=""
for b in zipscript-c postdel postunnuke racestats cleanup datacleaner rescan audiosort ng-undupe ng-deldir ng-chown sitewho passchk showlog dl_speedtest; do
	[ -e "$inst/bin/$b" ] && left="$left $b"
done
ok "[ $rc -eq 0 ] && [ -z '$left' ]" "make uninstall removes all installed binaries in $MODE mode (leftover:$left)"
rm -rf "$bt"

# 3. POSIX /bin/sh ./configure + --disable-* flag polarity (runs once in fluffer mode)
if [ "$MODE" = fluffer ]; then
	ct="$WORK/cfgtest"
	rm -rf "$ct"
	cp -a "$plain" "$ct"
	rm -f "$ct/zipscript/conf/zsconfig.h" "$ct/config.h" "$ct/config.status" "$ct/config.cache"
	( cd "$ct" && /bin/sh ./configure \
		--with-install-path="$ct/gl" \
		--disable-glftpd-specific \
		--disable-ss5 \
		--disable-format \
		--disable-expert \
		--disable-static \
		--enable-altwho \
		--disable-flac ) >"$WORK/_cfg" 2>&1; rc=$?
	ok "[ $rc -eq 0 ] && ! grep -qiE 'unexpected operator|==:' '$WORK/_cfg'" "/bin/sh ./configure runs cleanly without POSIX test errors"
	ok "cmp -s '$ct/zipscript/conf/zsconfig.h' '$ct/zipscript/conf/zsconfig.h.dist-nonglftpd'" "--disable-glftpd-specific copies zsconfig.h.dist-nonglftpd (not .dist/.ss5/.complete)"
	ok "! grep -q -- '-D_WITH_SS5' '$ct/zipscript/src/Makefile'" "--disable-ss5 does not enable -D_WITH_SS5"
	ok "grep -q -- '-D_WITH_NOFORMAT' '$ct/zipscript/src/Makefile'" "--disable-format keeps -D_WITH_NOFORMAT"
	ok "! grep -q -- '-static' '$ct/zipscript/src/Makefile'" "--disable-static does not enable -static"
	ok "grep -q -- '-D_WITH_ALTWHO' '$ct/sitewho/Makefile'" "--enable-altwho keeps -D_WITH_ALTWHO"
	rm -rf "$ct"
fi

summary
