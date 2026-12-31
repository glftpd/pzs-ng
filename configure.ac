dnl Process this file with autoconf to produce a configure script.

AC_INIT
AC_CONFIG_HEADERS([config.h])
#AC_PREFIX_DEFAULT(/glftpd/)

AC_CANONICAL_BUILD 
AC_CANONICAL_HOST 

dnl Checks for programs.
AC_PROG_CC

if [[ "$CC" = "gcc" ]]; then
	CFLAGS="$CFLAGS -W -Wall -Wundef -Wshadow -Wpointer-arith -Wcast-align -Wstrict-prototypes -Wmissing-prototypes -Wnested-externs -Winline"
fi

AC_PROG_GREP
if [[ -z "$GREP" ]]; then AC_MSG_ERROR([Couldn't find grep, quitting!]); fi
AC_PROG_EGREP
if [[ -z "$EGREP" ]]; then AC_MSG_ERROR([Couldn't find egrep or grep with -E option, quitting!]); fi
AC_PROG_SED
if [[ -z "$SED" ]]; then AC_MSG_ERROR([Couldn't find sed, quitting!]); fi
AC_CHECK_PROG(STRINGS, strings, strings)
if [[ -z "$STRINGS" ]]; then AC_MSG_ERROR([Couldn't find strings, quitting!]); fi
AC_CHECK_PROG(CUT, cut, cut)
if [[ -z "$CUT" ]]; then AC_MSG_ERROR([Couldn't find cut, quitting!]); fi
AC_CHECK_PROG(TR, tr, tr)
if [[ -z "$TR" ]]; then AC_MSG_ERROR([Couldn't find tr, quitting!]); fi
AC_CHECK_PROG(CP, cp, cp)
if [[ -z "$CP" ]]; then AC_MSG_ERROR([Couldn't find cp, quitting!]); fi
AC_CHECK_PROG(RM, rm, rm)
if [[ -z "$RM" ]]; then AC_MSG_ERROR([Couldn't find rm, quitting!]); fi
AC_CHECK_PROG(FILE, file, file)
if [[ -z "$FILE" ]]; then AC_MSG_ERROR([Couldn't find file, quitting!]); fi
AC_CHECK_PROG(INSTALL, install, install)
if [[ -z "$INSTALL" ]]; then AC_MSG_ERROR([Couldn't find install, quitting!]); fi
AC_CHECK_PROG(MAKE, make, make)
if [[ -z "$MAKE" ]]; then AC_MSG_ERROR([Couldn't find make, quitting!]); fi
AC_CHECK_PROG(UNAME, uname, uname)
if [[ -z "$UNAME" ]]; then AC_MSG_ERROR([Couldn't find uname, quitting!]); fi


dnl Checks for libraries.
LIBS=""

LCRYPT=""; PASSCHK=""
if [[ $($UNAME -s) != "OpenBSD" ]]; then
	#AC_CHECK_LIB(crypt, crypt, LCRYPT="-lcrypt", AC_MSG_ERROR([[Couldn't find libcrypt, quitting!]]))
	AC_CHECK_LIB(crypt, crypt, LCRYPT="-lcrypt")
fi

LZLIB_NG=""
AC_ARG_WITH([zlib_ng_path], [Path to zlib-ng library directory])
AC_ARG_WITH([zlib_ng_include], [Path to zlib-ng include directory])

if test -n "${with_zlib_ng_path}" && test -n "${with_zlib_ng_include}"; then
  CFLAGS="$CFLAGS -I${with_zlib_ng_include}"
  LDFLAGS="$LDFLAGS -L${with_zlib_ng_path}"

  AC_MSG_NOTICE([using custom paths for zlib-ng support: "${with_zlib_ng_path}" ])

  AC_CHECK_LIB(z-ng, zng_crc32,
  [LZLIB_NG="-lz-ng"],
  AC_MSG_ERROR([zlib library not found - please install]))
else
  AC_CHECK_LIB(z-ng, zng_crc32,
  [LZLIB_NG="-lz-ng"],
  [AC_MSG_NOTICE([zlib-ng support not enabled, for custom paths use with --with-zlib_ng_path=/custom/path --with-zlib_ng_include=/custom/path])])
fi

if test -n "$LZLIB_NG"; then
  LIBS="$LZLIB_NG"
  AC_DEFINE([USING_ZLIB_NG], [1], [Define if zlib-ng is available])
fi


AH_TEMPLATE([PZSNG_SSL_EXT], [Define to 1 to if you have the required SSL-libs in place])
PZSNG_SSL
if [[ -n "$SSL_LIBS" ]]; then
	PASSCHK="passchk"
	PASSCHK2="passchk-install"
fi

dnl Checks for header files.
m4_warn([obsolete],
[Update your code to rely only on HAVE_SYS_TIME_H,
then remove this warning and the obsolete code below it.
All current systems provide time.h; it need not be checked for.
Not all systems provide sys/time.h, but those that do, all allow
you to include it and time.h simultaneously.])dnl
AC_CHECK_HEADERS_ONCE([sys/time.h])
# Obsolete code to be removed.
if test $ac_cv_header_sys_time_h = yes; then
  AC_DEFINE([TIME_WITH_SYS_TIME],[1],[Define to 1 if you can safely include both <sys/time.h>
	     and <time.h>.  This macro is obsolete.])
fi
# End of obsolete code.

AC_HEADER_DIRENT
m4_warn([obsolete],
[The preprocessor macro 'STDC_HEADERS' is obsolete.
  Except in unusual embedded environments, you can safely include all
  C89 headers unconditionally.])dnl
# Autoupdate added the next two lines to ensure that your configure
# script's behavior did not change.  They are probably safe to remove.
AC_CHECK_INCLUDES_DEFAULT
AC_PROG_EGREP

AC_CHECK_HEADERS(pwd.h regex.h fnmatch.h fcntl.h errno.h, , AC_MSG_ERROR([[Couldn't find required header, quitting!]]))
AC_CHECK_HEADERS(sys/ipc.h sys/param.h sys/shm.h sys/time.h sys/uio.h sys/wait.h, , AC_MSG_ERROR([[Couldn't find required header, quitting!]]))
AC_CHECK_HEADERS(hsregex.h, CFLAGS="$CFLAGS -DUSE_HSREGEX")

dnl Checks for library functions.
AC_CHECK_FUNC(strlcpy, [AC_DEFINE(HAVE_STRLCPY, 1, [Define to 1 if you have the strlcpy() function available])])

dnl Checks for typedefs, structures, and compiler characteristics.
dnl This one isn't used yet.

dnl Features

dnl OS :)

case $host in
	*-solaris*)
		CFLAGS="$CFLAGS -D_SunOS_"
		SUNOBJS="strsep.o scandir.o"
		;;
	*bsd*)	
		CFLAGS="$CFLAGS -D_BSD_"
		;;
	*darwin*)	
		CFLAGS="$CFLAGS -D_OSX_"
		;;
esac

dnl sitestat5
AC_ARG_ENABLE(ss5, AS_HELP_STRING([--enable-ss5], [compiles the zipscript for use with SiteStat 5]), [
	if test "x$enableval" = "xyes"; then
		CFLAGS="$CFLAGS -D_WITH_SS5"
		! [[ -f zipscript/conf/zsconfig.h ]] && $CP -i zipscript/conf/zsconfig.h.ss5.dist zipscript/conf/zsconfig.h
	fi
	]
)

dnl glftpd-specific
AC_ARG_ENABLE(glftpd-specific,
        AS_HELP_STRING([--disable-glftpd-specific], [Disable glftpd-specific features, so that it works under wzdftpd/cuftpd]),
        [GLFTPD_SPECIFIC="$enableval"],
        [GLFTPD_SPECIFIC="yes"]
)

dnl fluffer
AC_ARG_ENABLE(fluffer,
        AS_HELP_STRING([--enable-fluffer], [Build for the fluffer ftpd (single-uid): glftpd-compatible hooks, but no suid helpers and no binary-log tools. Point --with-glpath at the fluffer chroot. Enabled automatically when the glpath has etc/fluffer.conf or conf/fluffer.conf and no bin/glftpd.]),
        [FLUFFER="$enableval"],
        [FLUFFER="auto"]
)

dnl noformat
NOFORMAT="-D_WITH_NOFORMAT"
AC_ARG_ENABLE(format, AS_HELP_STRING([--enable-format], [compiles the zipscript to format the output]), [
	if test "x$enableval" = "xyes"; then NOFORMAT=""; fi
])

dnl expert
AC_ARG_ENABLE(expert, AS_HELP_STRING([--enable-expert], [expert mode - uses full config]), [
	if test "x$enableval" = "xyes"; then
		! [[ -f zipscript/conf/zsconfig.h ]] && $CP -i zipscript/conf/zsconfig.h.complete zipscript/conf/zsconfig.h
	fi
	]
)

dnl altwho
ALTWHO="-D_WITH_ALTWHO"
AC_ARG_ENABLE(altwho, AS_HELP_STRING([--disable-altwho], [compiles the sitewho to not use an alternative output on single user who lookups]), [
	if test "x$enableval" = "xno"; then ALTWHO=""; fi
])

dnl flac_headers
AC_ARG_ENABLE(flac, AS_HELP_STRING([--disable-flac], [disable flacinfo support]), , [enable_flac=check])

FLAC_HEADERS=""
FLAC_LIBS=""
AS_IF([test "x$enable_flac" != xno], [
	AC_CHECK_HEADERS([FLAC/metadata.h FLAC/format.h])
	if test "x$ac_cv_header_FLAC_metadata_h" = "xyes" && test "x$ac_cv_header_FLAC_format_h" = "xyes"; then
		FLAC_HEADERS="-DHAVE_FLAC_HEADERS"
		FLAC_LIBS="-lFLAC"
	elif test "x$enable_flac" != "xcheck"; then
		AC_MSG_ERROR([Couldn't find required flacheaders. Install libflac development files if you want to have flacinfo support.])
	fi
])
AC_SUBST(FLAC_HEADERS)
AC_SUBST(FLAC_LIBS)

dnl Static linking :)
AC_ARG_ENABLE(static, AS_HELP_STRING([--enable-static], [enable static linking of zs-c]), [
	if test "x$enableval" = "xyes"; then
		CFLAGS="$CFLAGS -static"
		static="yes"
	fi
])
if test "$static" = "yes"; then
  AC_MSG_RESULT([NOTICE: linking statically (--enable-static).])
else
  AC_MSG_RESULT([NOTICE: linking dynamically.])
fi

dnl Hardening flags (probed for toolchain/OS/static compatibility)
HARDEN_LDFLAGS=""
AC_ARG_ENABLE(hardening,
        AS_HELP_STRING([--disable-hardening], [disable compiler and linker hardening flags]),
        [enable_hardening="$enableval"],
        [enable_hardening="yes"]
)
if test "x$enable_hardening" != "xno"; then
  AC_MSG_CHECKING([for -fstack-protector-strong])
  saved_CFLAGS="$CFLAGS"
  CFLAGS="$CFLAGS -fstack-protector-strong"
  AC_LINK_IFELSE([AC_LANG_PROGRAM([], [char b[16]; b[0] = 0; return b[0];])],
    [AC_MSG_RESULT([yes])],
    [CFLAGS="$saved_CFLAGS"; AC_MSG_RESULT([no])])

  case " $CFLAGS " in
    *" -fsanitize="*|*" -O0 "*|*" -D_FORTIFY_SOURCE"*) ;;
    *)
      AC_MSG_CHECKING([for -D_FORTIFY_SOURCE=2])
      AC_COMPILE_IFELSE([AC_LANG_PROGRAM([], [
#if !defined(__OPTIMIZE__) || __OPTIMIZE__ <= 0 || defined(_FORTIFY_SOURCE)
#error skip
#endif
])], [
        saved_CFLAGS="$CFLAGS"
        CFLAGS="$CFLAGS -D_FORTIFY_SOURCE=2"
        AC_LINK_IFELSE([AC_LANG_PROGRAM([], [return 0;])],
          [AC_MSG_RESULT([yes])],
          [CFLAGS="$saved_CFLAGS"; AC_MSG_RESULT([no])])
      ], [AC_MSG_RESULT([skipped])])
      ;;
  esac

  is_static="no"
  if test "x$static" = "xyes"; then is_static="yes"; fi
  case " $CFLAGS $LDFLAGS " in *" -static "*) is_static="yes" ;; esac

  if test "x$is_static" = "xno"; then
    AC_MSG_CHECKING([for -fPIE -pie])
    saved_CFLAGS="$CFLAGS"; saved_LDFLAGS="$LDFLAGS"
    CFLAGS="$CFLAGS -fPIE"; LDFLAGS="$LDFLAGS -pie"
    AC_LINK_IFELSE([AC_LANG_PROGRAM([], [return 0;])],
      [HARDEN_LDFLAGS="$HARDEN_LDFLAGS -pie"; AC_MSG_RESULT([yes])],
      [CFLAGS="$saved_CFLAGS"; LDFLAGS="$saved_LDFLAGS"; AC_MSG_RESULT([no])])
  fi

  for hflag in -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack; do
    if test "x$is_static" = "xyes" && test "x$hflag" = "x-Wl,-z,now"; then
      continue
    fi
    AC_MSG_CHECKING([for $hflag])
    saved_LDFLAGS="$LDFLAGS"
    LDFLAGS="$LDFLAGS $hflag"
    AC_LINK_IFELSE([AC_LANG_PROGRAM([], [return 0;])],
      [HARDEN_LDFLAGS="$HARDEN_LDFLAGS $hflag"; AC_MSG_RESULT([yes])],
      [LDFLAGS="$saved_LDFLAGS"; AC_MSG_RESULT([no])])
  done
fi
AC_SUBST(HARDEN_LDFLAGS)

dnl Install-path
AC_ARG_WITH(install-path,
            AS_HELP_STRING([--with-install-path=PATH],
                           [specify nondefault path to install software (/glftpd per default)]),
            INSTALLPATH="$withval")
dnl for compatability
if [[ "x$INSTALLPATH" = "x" ]]; then
    AC_ARG_WITH(glpath, 
                AS_HELP_STRING([--with-glpath=PATH],
                               [specify nondefault path to install software (/glftpd per default) (USE --with-install-path INSTEAD!)]),
                INSTALLPATH="$withval", INSTALLPATH="/glftpd")
fi

NGSUID_BINS="ng-undupe ng-deldir ng-chown"

dnl GL version =)
if [[ "x$GLFTPD_SPECIFIC" = "xyes" ]]; then
    AC_ARG_ENABLE(gl132, AS_HELP_STRING([--enable-gl132], [disable autodetect of glversion, and compile bot binaries for glftpd 1.32]),
                  GLVERSION="-DGLVERSION=13232"
                  AC_MSG_RESULT([NOTICE: compiling bot binaries for glftpd 1.32. (--enable-gl132).]),
                  GLVERSION="detect")

    if [[ "$GLVERSION" = "detect" ]]; then
      AC_ARG_ENABLE(gl200, AS_HELP_STRING([--enable-gl200], [disable autodetect of glversion, and compile bot binaries for glftpd 2.00]),
                    GLVERSION="-DGLVERSION=20032"
                    AC_MSG_RESULT([NOTICE: compiling bot binaries for glftpd 2.00. (--enable-gl200).]),
                    GLVERSION="detect")
      if [[ "$GLVERSION" = "detect" ]]; then
          AC_ARG_ENABLE(gl201, AS_HELP_STRING([--enable-gl201], [disable autodetect of glversion, and compile bot binaries for glftpd 2.01]),
                        GLVERSION="-DGLVERSION=20132"
                        AC_MSG_RESULT([NOTICE: compiling bot binaries for glftpd 2.01. (--enable-gl201).]),
                        GLVERSION="detect")
        if [[ "$GLVERSION" = "detect" ]]; then
            AC_ARG_ENABLE(gl201-64, AS_HELP_STRING([--enable-gl201-64], [disable autodetect of glversion, and compile bot binaries for glftpd 2.01 64bit]),
                          GLVERSION="-DGLVERSION=20164"
                          AC_MSG_RESULT([NOTICE: compiling bot binaries for glftpd 2.01 64bit. (--enable-gl201-64).]),
                          GLVERSION="detect")
          if [[ "$GLVERSION" = "detect" ]]; then
              AC_ARG_ENABLE(gl202-32, AS_HELP_STRING([--enable-gl202-32], [disable autodetect of glversion, and compile bot binaries for glftpd 2.02 32bit and above]),
                            GLVERSION="-DGLVERSION=20232"
                            AC_MSG_RESULT([NOTICE: compiling bot binaries for glftpd 2.02 32bit and above. (--enable-gl202-32).]),
                            GLVERSION="detect")
            if [[ "$GLVERSION" = "detect" ]]; then
                AC_ARG_ENABLE(gl202-64, AS_HELP_STRING([--enable-gl202-64], [disable autodetect of glversion, and compile bot binaries for glftpd 2.02 64bit and above]),
                              GLVERSION="-DGLVERSION=20264"
                              AC_MSG_RESULT([NOTICE: compiling bot binaries for glftpd 2.02 64bit and above. (--enable-gl202-64).]),
                              GLVERSION="detect")
            fi
          fi
        fi
      fi
    fi

    if [[ "x$FLUFFER" = "xauto" ]]; then
      FLUFFER="no"
      for flconf in etc/fluffer.conf conf/fluffer.conf; do
        if [[ -f "${INSTALLPATH}/$flconf" ]]; then
          if [[ -x "${INSTALLPATH}/bin/glftpd" ]]; then
            AC_MSG_RESULT([NOTICE: found ${INSTALLPATH}/$flconf next to bin/glftpd - building for glftpd. Use --enable-fluffer to build for fluffer.])
          else
            FLUFFER="yes"
            AC_MSG_RESULT([NOTICE: found ${INSTALLPATH}/$flconf - building for fluffer (--disable-fluffer to override).])
          fi
          break
        fi
      done
    fi
    if [[ "x$FLUFFER" = "xyes" ] && [ "$GLVERSION" = "detect" ]]; then
      GLVERSION="-DGLVERSION=20264"
      AC_MSG_RESULT([NOTICE: fluffer mode: treating as glftpd 2.02-compatible (64bit).])
    fi
    if [[ "$GLVERSION" = "detect" ]]; then
      if [[ ! -d "$INSTALLPATH" ] || [ ! -x "${INSTALLPATH}/bin/glftpd" ]]; then
        AC_MSG_ERROR([Invalid glpath "$INSTALLPATH". Use ./configure --with-install-path=PATH with a valid path! (or --enable-gl(132|200|201|201-64|202-32|202-64) to disable autodetect).
               If you're NOT using glftpd, use --disable-glftpd-specific. Quitting!])
      fi
      glversion="`$STRINGS $INSTALLPATH/bin/glftpd | $GREP -i '^glftpd ' | $CUT -c8-11 | $TR -d '.'``$FILE $INSTALLPATH/bin/glftpd | $CUT -d':' -f2 | $CUT -c6,7`"
      if [[ `echo "$glversion" | $EGREP "^(13232|20032|(2(0[1-9]|[1-9][0-9])(32|64)))$"` ]]; then
        glusevers="$glversion"
        if [[ `echo "$glversion" | $EGREP "^2(0[2-9]|[1-9][0-9])32$"` ]]; then
          glusevers="20232"
        else
          if [[ `echo "$glversion" | $EGREP "^2(0[2-9]|[1-9][0-9])64$"` ]]; then
            glusevers="20264"
          fi
        fi
        GLVERSION="-DGLVERSION=$glusevers"
        glversion="`echo "$glversion" | $SED 's/^\(.\)\(.*\)\(..\)$/\1\.\2 \3bit/'`"
        AC_MSG_RESULT([NOTICE: detected glversion, compiling bot binaries for glftpd $glversion.])
      else
        AC_MSG_ERROR([Couldn't detect glversion, please run ./configure --enable-gl132 or --enable-gl200 or --enable-gl201 or enable-gl201-64 or --enable-gl202-32 or --enable-gl202-64. Quitting!])
      fi
    fi
    AC_SUBST(GLVERSION)

    USING_GLFTPD="-DUSING_GLFTPD=1"
    SITEWHO="swho"
    SHOWLOG="showlog"
    SHOWLOG_INSTALL="showlog-install"
    if [[ "x$FLUFFER" = "xyes" ]]; then
      USING_FLUFFER="-DUSING_FLUFFER=1"
      NGSUID_BINS=""
      SITEWHO=""
      SHOWLOG=""
      SHOWLOG_INSTALL=""
      AC_MSG_RESULT([NOTICE: fluffer mode: skipping suid helpers (ng-undupe/ng-deldir/ng-chown), sitewho and showlog.])
    fi
fi

AC_SUBST(USING_GLFTPD)
AC_SUBST(USING_FLUFFER)
AC_SUBST(NGSUID_BINS)
AC_SUBST(SITEWHO)
AC_SUBST(SHOWLOG)
AC_SUBST(SHOWLOG_INSTALL)

AC_SUBST(SUNOBJS)
AC_SUBST(NOFORMAT)
AC_SUBST(ALTWHO)
AC_SUBST(INSTALLPATH)
AC_SUBST(STATIC)
AC_SUBST(LCRYPT)
AC_SUBST(LCRYPTO)
AC_SUBST(LZLIB_NG)
AC_SUBST(LIBS)

AC_SUBST(PASSCHK)
AC_SUBST(PASSCHK2)
AC_SUBST(MAKE)

AC_CONFIG_FILES([Makefile zipscript/src/Makefile zipscript/utils/Makefile sitebot/src/Makefile sitewho/Makefile sitewho/sitewho.conf lib/Makefile lib/strl/Makefile])
AC_OUTPUT

if [[ ! -f zipscript/conf/zsconfig.h ]]; then
    if [[ "x$USING_GLFTPD" = "x" ]]; then
        $CP -i zipscript/conf/zsconfig.h.dist-nonglftpd zipscript/conf/zsconfig.h
    else
        $CP -i zipscript/conf/zsconfig.h.dist zipscript/conf/zsconfig.h
    fi
fi

if [[ "$PASSCHK" = "" ]]; then
AC_MSG_RESULT(
$( echo )
libcrypt/OpenSSL not found. Not building passchk)
fi

AC_MSG_RESULT(
$( echo )
The makefiles are now configured. Next up you need to edit
zipscript/conf/zsconfig.h to fit your needs. Please see
README.ZSCONFIG for a complete list of options.
)

if [[ "x$FLAC_HEADERS" != "x" ]]; then
AC_MSG_RESULT(
$( echo )ATTENTION! You are compiling with FLAC support enabled.
 This requires third party libs to be accessible in your chroot.
 For this you are advised to run libcopy.sh after installation.
)
fi

if [[ "x$GLFTPD_SPECIFIC" = "xyes" ]]; then
RESULT="Also be sure to edit sitewho/sitewho.conf. The conf has
all config options for the sitewho binary.

When done type 'make' to compile.
"
else
RESULT="You've compiled pzs-ng in "ftpd-agnostic" mode, this means
that all glftpd-specific features have been disabled. Good luck!
"
fi
AC_MSG_RESULT($RESULT)
