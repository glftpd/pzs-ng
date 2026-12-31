#!/bin/bash

###############################################################################
#
# LIBCOPY v1.8 by psxc
######################
#
# This small script (ripped from glinstall.sh ;) will copy libs used by files
# in glftpd's (or fluffer's) bin dir.
# The script should be run after the zipscript is installed.
# You should also use this script any time there is changes in your bin dir, or
# you upgrade your system.
#
###############################################################################

# a list of possible paths to glroot
possible_glroot_paths="/glftpd /jail/glftpd /usr/glftpd /usr/jail/glftpd /usr/local/glftpd /usr/local/jail/glftpd /$HOME/glftpd /glftpd/glftpd /opt/glftpd /fluffer"

# bins needed for pzs-ng to run
needed_bins="sh cat grep egrep unzip wc find ls bash mkdir rmdir rm mv cp awk ln basename dirname head tail cut tr wc sed date sleep touch gzip"
zs_bins="zipscript-c postdel postunnuke racestats cleanup datacleaner rescan ng-undupe ng-deldir ng-chown audiosort"
#
###################################
# CODEPART - PLEASE DO NOT CHANGE #
###################################

version="1.6 (pzs-ng version)"

# a glftpd root has bin/glftpd; a fluffer chroot has etc/fluffer.conf or
# conf/fluffer.conf (the daemon binary lives outside the chroot)
is_root() {
  [ -e "$1/bin/glftpd" ] || [ -e "$1/etc/fluffer.conf" ] || [ -e "$1/conf/fluffer.conf" ]
}

# Set system type
case $(uname -s) in
    Linux) os=linux ;;
    *[oO][pP][eE][nN][bB][sS][dD]*) os=openbsd ;;
    *[Dd][Aa][Rr][Ww][Ii][Nn]*) os=darwin ;;
    *[Nn][Ee][Tt][Bb][Ss][Dd]*) os=netbsd ;;
    *[fF][rR][eE][eE][bB][sS][dD]*)
        bsdrel=$(uname -r)
        bsdmajor=$(printf '%s\n' "$bsdrel" | sed 's/[^0-9].*//')
        bsdminor=$(printf '%s\n' "$bsdrel" | sed -n 's/^[0-9]*\.\([0-9]*\).*/\1/p')
        : "${bsdmajor:=0}" "${bsdminor:=0}"
        if [ "$bsdmajor" -gt 5 ] || { [ "$bsdmajor" -eq 5 ] && [ "$bsdminor" -ge 2 ]; }; then
           os=freebsd5
        else
           os=freebsd4
        fi
        ;;
    *)
        echo "Sorry, but this util does not support the $(uname -s) platform."
        exit 1
        ;;
esac

if [ "$os" = "darwin" ]; then
  needed_bins="$needed_bins tcsh"
else
  needed_bins="$needed_bins ldconfig"
fi

# Ensure we have all useful paths in our $PATH
PATH="$PATH:/bin:/usr/bin:/usr/local/bin:/sbin:/usr/sbin:/usr/local/sbin:\
/usr/libexec:/usr/compat/linux/bin:/usr/compat/linux/sbin:/usr/compat/linux/usr/bin:\
/usr/compat/linux/usr/sbin"

if [ $# -eq 0 ]; then
	for possible_glroot in $possible_glroot_paths; do
		if is_root "${possible_glroot}"; then
		glroot=${possible_glroot}
		break
		fi
	done

	if [ -z ${glroot} ]; then
		echo ""
		echo "This util will try to copy the necessary libs into your"
		echo "glftpd or fluffer environment."
		echo ""
		echo "Usage: $0 /path/to/glftpd-root-dir (or fluffer chroot)"
		echo ""
		exit 0
	fi
else
	glroot=$1
	if ! is_root "/$glroot"; then
		echo ""
		echo "Oops! I think you wrote wrong path. I can't find"
		echo "$glroot/bin/glftpd or $glroot/{etc,conf}/fluffer.conf - Exiting."
		exit 0
	fi
fi

# fluffer: no suid helpers are built, and the chroot's ld.so.conf also
# lists fluffer's own library dirs, so keep it instead of rebuilding it
fluffer=""
if [ ! -e "$glroot/bin/glftpd" ]; then
  fluffer=1
  zs_bins="zipscript-c postdel postunnuke racestats cleanup datacleaner rescan audiosort"
fi

lddsequence() {
    echo -n "   $(basename $lib): "
    libdir="$(dirname $lib)"
    if [ -f "$lib" ]; then
       # Check if this is a non-standard library path (like from LD_LIBRARY_PATH)
       if [[ "$libdir" == /lib* || "$libdir" == /usr/lib* || "$libdir" == /usr/local/lib* ]]; then
           # Standard path - preserve structure
           mkdir -p "$glroot$libdir"
           rm -f "$glroot$lib"
           cp -fRH "$lib" "$glroot$libdir"
           echo "$libdir" >> "$glroot/etc/ld.so.conf"
           echo "OK"
       else
           # Non-standard path (like from LD_LIBRARY_PATH) - put in /lib or /lib/x86_64-linux-gnu
           # Try to detect if it's 64-bit or 32-bit
           if file -L "$lib" 2>/dev/null | grep -q "x86-64"; then
               libdir="/lib/x86_64-linux-gnu"
           elif file -L "$lib" 2>/dev/null | grep -Eq "ARM aarch64|aarch64"; then
               libdir="/lib/aarch64-linux-gnu"
           elif file -L "$lib" 2>/dev/null | grep -Eq "ARM, EABI5"; then
               libdir="/lib/arm-linux-gnueabihf"
           elif file -L "$lib" 2>/dev/null | grep -Eq "Intel 80386|80386"; then
               libdir="/lib/i386-linux-gnu"
           else
               libdir="/lib"
           fi
           mkdir -p "$glroot$libdir"
           rm -f "$glroot$libdir/$(basename $lib)"
           cp -fRH "$lib" "$glroot$libdir/"
           echo "$libdir" >> "$glroot/etc/ld.so.conf"
           echo "OK (non-standard path, moved to $libdir)"
       fi
    elif [ -f "/usr/compat/linux/$lib" ]; then
       mkdir -p "$glroot/usr/compat/linux"
       rm -f "$glroot/usr/compat/linux/$(basename $lib)"
       cp -fRH "/usr/compat/linux/$lib" "$glroot/usr/compat/linux/"
       echo "$libdir" >> "$glroot/etc/ld.so.conf"
       echo "OK"
    else
       echo -e '\033[1;31mFailed!\033[0m'" You must find & copy $(basename $lib) to $glroot$libdir manually."
    fi
}

# homemade 'which' command by js
mywhich() {
  unset binname; for p in `echo $PATH | tr -s ':' '\n'`; do test -x $p/$bin && { binname=$p/$bin; break; }; done;
}

if [ -z "$1" ]; then
  clear 2>/dev/null
fi
echo -e "\n"'\033[1;31m'"LibCopy v$version"'\033[0m'"\n\nUsing glroot: $glroot\n\nMaking sure all bins are present:"
for bin in $needed_bins; do
  echo -n "$bin:"
  mywhich
  if [ ! -z $binname ]; then
    if [ -e ${binname}.real ]; then
      rm -f "$glroot/bin/$bin"
      cp ${binname}.real "$glroot/bin/$bin"
    else
      rm -f "$glroot/bin/$(basename $binname)"
      cp ${binname} $glroot/bin/
    fi
    echo -n "COPIED  "
  else
    echo -en '\033[1;31mNOT FOUND!!!  \033[0m'
  fi
done
for bin in $zs_bins; do
  echo -n "$bin:"
  if [ ! -e $glroot/bin/$bin ]; then
      echo -en '\033[1;31mNOT FOUND!!!  \033[0m'
  else
   echo -n "OK  "
  fi
done

echo -e "\n\nCopying required shared library files:"
if [ -n "$fluffer" ]; then
  touch "$glroot/etc/ld.so.conf"
else
  echo -n "" > "$glroot/etc/ld.so.conf"
fi
case $os in
    openbsd)
      openrel=`uname -r | tr -cd '0-9' | cut -b 1-2`
      if [ $openrel -ge 40 ]; then
        ldd $glroot/bin/* 2>/dev/null | awk '{print $7, $1}' | grep -e "^/" | grep -v "00000000$" | awk '{print $1}' | sort | uniq | while read lib; do
          lddsequence
        done
      elif [ $openrel -ge 34 ]; then
        ldd $glroot/bin/* 2>/dev/null | awk '{print $5, $1}' | grep -e "^/" | grep -v "00000000$" | awk '{print $1}' | sort | uniq | while read lib; do
          lddsequence
        done
      else
        ldd $glroot/bin/* 2>/dev/null | awk '{print $3, $4}' | grep -e "^/" | grep -v "00000000)$" | awk '{print $1}' | sort | uniq | while read lib; do
          lddsequence
        done
      fi
    ;;
    darwin)
        otool -L $glroot/bin/* 2>/dev/null | awk '{print $1}' | grep -e "^/" | grep -v "$glroot/bin/" | sort | uniq | while read lib; do
          lddsequence
        done
    ;;
    *)
	bindir="`echo $glroot/bin | tr -s '/'`"
	ldd $bindir/* 2>/dev/null | grep -v "^$bindir" | tr ' \t' '\n' | grep -e "^/" | sort | uniq | while read lib; do
          lddsequence
        done
esac

case $os in
	freebsd4)
		bsdlibs="/usr/libexec/ld-elf.so.1"
		;;
	freebsd5)
		bsdlibs="/libexec/ld-elf.so.1"
		;;
	openbsd)
		bsdlibs="/usr/libexec/ld.so"
		;;
	netbsd)
		bsdlibs="/usr/libexec/ld.so /usr/libexec/ld.elf_so"
		;;
	linux)
		bsdlibs=""
		for ldpath in \
		  /lib/ld-linux-aarch64.so.1 /lib/ld-linux-armhf.so.3 \
		  /lib64/ld-linux-x86-64.so.2 /lib/ld-linux.so.2 \
		  /lib/ld-musl-aarch64.so.1 /lib/ld-musl-armhf.so.1 \
		  /lib/ld-musl-x86_64.so.1 /lib/ld-musl-i386.so.1; do
		  if [ -e "$ldpath" ]; then
		    bsdlibs="$bsdlibs $ldpath"
		  fi
		done
		bsdlibs="${bsdlibs# }"
		if [ -z "$bsdlibs" ]; then
		  case "$(uname -m)" in
		    aarch64|arm64) bsdlibs="/lib/ld-linux-aarch64.so.1" ;;
		    armv*l|armhf)  bsdlibs="/lib/ld-linux-armhf.so.3" ;;
		    x86_64)        bsdlibs="/lib64/ld-linux-x86-64.so.2" ;;
		    *)             bsdlibs="/lib/ld-linux.so.2" ;;
		  esac
		fi
		echo -e "\nCopying needed resolv-libs (if needed)..."
		for linuxdir in /lib /lib64 /lib/i386-linux-gnu /lib/x86_64-linux-gnu /lib/aarch64-linux-gnu /lib/arm-linux-gnueabihf; do
		  for linuxlib in "$linuxdir"/libnss_dns-*.so "$linuxdir"/libnss_dns.so.* "$linuxdir"/libresolv-*.so "$linuxdir"/libresolv.so.* ; do
		    [[ -e "$linuxlib" ]] && {
		      echo -n "   $(basename "$linuxlib")"
		      mkdir -p "$glroot$linuxdir"
		      rm -f "$glroot$linuxdir/$(basename "$linuxlib")"
		      cp -fRH "$linuxlib" "$glroot$linuxdir/"
		      echo "$linuxdir" >> "$glroot/etc/ld.so.conf"
		      echo " OK ($linuxdir)"
		    }
		  done
		done
		echo -n "   resolvconf"
		[[ -d /etc/resolvconf ]] && {
		  cp -fRp /etc/resolvconf $glroot/etc/
		  echo " OK"
		} || {
		  echo " NOT NEEDED"
		}
		echo ""
		;;
	darwin)
		bsdlibs="/usr/lib/dyld /usr/lib/dylib1.o /usr/lib/system/libmathCommon.A.dylib"
		;;
	*)
		echo "No special library needed on this platform."
		bsdlibs=""
		;;
esac

echo -e "\nCopying your system's run-time library linker(s):"
echo "(NOTE: Searches can take a couple of minutes, please be patient.)"
libfailed=0

if [ ! -z "$bsdlibs" ]; then
        for bsdlib in $bsdlibs; do
            bsdlibdir=${bsdlib%/*}
            mkdir -p "$glroot$bsdlibdir"
            echo -n "   $(basename $bsdlib): "
            if [ -e "$bsdlib" ]; then
		rm -f "$glroot$bsdlibdir/$(basename "$bsdlib")"
                cp -fRH "$bsdlib" "$glroot$bsdlibdir/"
                echo "OK"
            else
                echo -n "Searching . . . " 
                file=$(find / -name "$(basename "$bsdlib")" 2>/dev/null | head -1)
                if [ -n "$file" ]; then
		    rm -f "$glroot$bsdlibdir/$(basename "$file")"
                    cp -fRH "$file" "$glroot$bsdlibdir/"
                    echo "OK"
                else
                    echo -e '\033[1;31mFailed!\033[0m'
                    libfailed="1"
                fi
            fi
        done
        [ $libfailed -eq 1 ] && echo "You must install and copy the missing libraries to $glroot$bsdlibdir manually." 
fi

echo -ne "\nConfiguring the shared library cache . . . "
sort "$glroot/etc/ld.so.conf" | uniq >"$glroot/etc/ld.so.temp" && mv "$glroot/etc/ld.so.temp" "$glroot/etc/ld.so.conf"
lddlist="`cat $glroot/etc/ld.so.conf | tr '\n' ' '`"
case $os in
    linux)
        chroot "$glroot" /bin/ldconfig
        ;;
    *bsd*)
        mkdir -p "$glroot/usr/lib"
        mkdir -p "$glroot/var/run"
        chroot "$glroot" /bin/ldconfig $lddlist
        ;;
    esac
echo "Done."

echo
echo "If you got errors, please fix them and re-run the program."
echo "If you didn't get any errors - have phun!"
echo

exit 0

