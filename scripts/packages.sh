# Userland packages. Libraries go into the sysroot ($SYS/usr); programs are
# installed into $WORK/pkgroot, from where the rootfs stage picks them up.
# shellcheck shell=bash

stage_packages() {
	local PKG=$WORK/pkgroot
	rm -rf "$PKG"; mkdir -p "$PKG"
	target_env

	log "  gpm $GPM_VER (the touchscreen as a mouse)"
	unpack "gpm-$GPM_VER.tar.gz"
	run gpm-patch patch -p1 -i "$TOP/src/touch/gpm-evabs.patch"
	# without its configure, which would need autotools here; the parts are those of src/Makefile.in
	cd src
	local d
	for d in SYSLOG VSYSLOG SYSLOG_H LINUX_INPUT_H LINUX_MAJOR_H LINUX_TTY_H SYS_SYSMACROS_H __U32; do
		echo "#define HAVE_$d 1"
	done > headers/config.h
	cat >> headers/config.h <<-EOF
	#define PACKAGE_VERSION "$GPM_VER"
	#define GPM_ABI_LEV 2
	#define GPM_ABI_AGE 1
	#define GPM_ABI_REV 0
	#define GPM_ABI_FULL "2.1.0"
	#define SYSCONFDIR "/etc"
	#define SBINDIR "/usr/sbin"
	#include <stdlib.h>
	#include <string.h>
	#include <strings.h>
	#include <sys/sysmacros.h>
	EOF
	local G="$T-gcc -Os -m3 -std=gnu17 -fcommon -w -D_GNU_SOURCE -DHAVE_CONFIG_H -I. -include headers/config.h"
	mkdir -p "$PKG/usr/sbin"
	run gpm-build $G -o "$PKG/usr/sbin/gpm" mice.c twiddler.c synaptics.c report.c tools.c \
		daemon/*.c generic/isodigit.c generic/getsym.c -lm
	# the library goes into ncurses and mc
	run gpm-lib $G -fPIC -c lib/liblow.c lib/libhigh.c lib/libxtra.c lib/report-lib.c tools.c
	rm -f "$SYS/usr/lib/libgpm.a"
	"$T-ar" rcs "$SYS/usr/lib/libgpm.a" {liblow,libhigh,libxtra,report-lib,tools}.o
	cp headers/gpm.h "$SYS/usr/include/"

	log "  ncurses $NCURSES_VER (wide chars, shared)"
	unpack "ncurses-$NCURSES_VER.tar.gz"
	mkdir -p _b && cd _b
	run ncurses-configure ../configure --host=$T --build="$(gcc -dumpmachine)" --prefix=/usr \
		--with-shared --without-normal --without-debug --without-cxx --without-cxx-binding \
		--without-ada --without-progs --without-tests --without-manpages --disable-db-install \
		--enable-widec --enable-pc-files --with-pkg-config-libdir=/usr/lib/pkgconfig \
		--with-default-terminfo-dir=/usr/share/terminfo --with-terminfo-dirs=/usr/share/terminfo \
		--disable-stripping --with-gpm --without-dlsym
	run ncurses-build make -j"$J"
	run ncurses-install make DESTDIR="$SYS" install
	# mc looks for <ncurses/ncurses.h> and -lncurses
	ln -sfn . "$SYS/usr/include/ncurses"
	ln -sf libncursesw.so "$SYS/usr/lib/libncurses.so"
	# curses.h from a C23 compiler leaves out <stdbool.h>; programs below need it
	local BOOL="-include stdbool.h"

	log "  nano $NANO_VER"
	unpack "nano-$NANO_VER.tar.xz"
	run nano-configure env CFLAGS="$CFLAGS $BOOL" NCURSESW_LIBS=-lncursesw NCURSESW_CFLAGS= \
		./configure --host=$T --prefix=/usr --disable-nls --disable-libmagic --disable-speller --enable-utf8
	run nano-build make -j"$J"
	run nano-install make DESTDIR="$PKG" install

	log "  dialog $DIALOG_VER"
	unpack "dialog-$DIALOG_VER.tgz" "dialog-$DIALOG_VER"
	run dialog-patch patch -p1 -i "$TOP/src/touch/dialog-touch.patch"
	run dialog-configure env CFLAGS="$CFLAGS $BOOL" ./configure --host=$T --prefix=/usr \
		--with-ncursesw --with-curses-dir="$SYS/usr" --enable-widec --disable-nls --disable-rpath-hack
	run dialog-build make -j"$J"
	run dialog-install make DESTDIR="$PKG" install

	log "  htop $HTOP_VER"
	unpack "htop-$HTOP_VER.tar.xz"
	run htop-configure env CFLAGS="$CFLAGS $BOOL" ./configure --host=$T --prefix=/usr \
		--enable-unicode --disable-sensors --disable-capabilities --disable-delayacct \
		--disable-hwloc --disable-affinity --disable-unwind
	run htop-build make -j"$J"
	run htop-install make DESTDIR="$PKG" install

	log "  dropbear $DROPBEAR_VER"
	unpack "dropbear-$DROPBEAR_VER.tar.bz2"
	# --disable-harden: with -fPIE/-pie this toolchain produces a binary that crashes
	run dropbear-configure ./configure --host=$T --prefix=/usr --disable-zlib --disable-harden \
		--disable-wtmp --disable-lastlog --disable-utmp --disable-utmpx --disable-wtmpx \
		--disable-pututline --disable-pututxline
	run dropbear-build make -j"$J" PROGRAMS="dropbear dbclient dropbearkey scp" MULTI=1
	install -D -m 755 dropbearmulti "$PKG/usr/bin/dropbearmulti"
	for p in dropbear dbclient dropbearkey scp ssh; do ln -sf dropbearmulti "$PKG/usr/bin/$p"; done

	log "  openssh $OPENSSH_VER (sftp-server only)"
	unpack "openssh-$OPENSSH_VER.tar.gz"
	run openssh-configure ./configure --host=$T --prefix=/usr --libexecdir=/usr/libexec \
		--sysconfdir=/etc/ssh --without-openssl --without-zlib --without-pam --without-selinux \
		--without-kerberos5 --without-ldns --without-libedit --without-security-key-builtin \
		--disable-pkcs11 --disable-security-key --without-hardening --without-stackprotect \
		--without-pie --disable-strip
	run openssh-build make -j"$J" sftp-server
	install -D -m 755 sftp-server "$PKG/usr/libexec/sftp-server"

	log "  zlib $ZLIB_VER"
	unpack "zlib-$ZLIB_VER.tar.gz"
	run zlib-configure ./configure --prefix=/usr --shared
	run zlib-build make -j"$J"
	run zlib-install make DESTDIR="$SYS" install

	log "  pcre2 $PCRE2_VER (no JIT: there is none for SuperH)"
	unpack "pcre2-$PCRE2_VER.tar.bz2"
	# CMake: the autotools build relinks against the host's /usr/lib on install
	run pcre2-configure cmake -S . -B _b -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=sh \
		-DCMAKE_C_COMPILER=$T-gcc -DCMAKE_C_FLAGS="-Os -m3" -DCMAKE_BUILD_TYPE=MinSizeRel \
		-DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
		-DCMAKE_FIND_ROOT_PATH="$SYS" -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
		-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
		-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY -DBUILD_SHARED_LIBS=ON -DBUILD_STATIC_LIBS=OFF \
		-DPCRE2_BUILD_PCRE2GREP=OFF -DPCRE2_BUILD_TESTS=OFF -DPCRE2_SUPPORT_JIT=OFF \
		-DPCRE2_SUPPORT_LIBREADLINE=OFF -DPCRE2_SUPPORT_LIBEDIT=OFF \
		-DPCRE2_SUPPORT_LIBZ=OFF -DPCRE2_SUPPORT_LIBBZ2=OFF
	run pcre2-build cmake --build _b -j"$J"
	run pcre2-install env DESTDIR="$SYS" cmake --install _b

	log "  libffi $LIBFFI_VER"
	unpack "libffi-$LIBFFI_VER.tar.gz"
	run libffi-configure ./configure --host=$T --with-sysroot="$SYS" --prefix=/usr \
		--disable-static --enable-shared --disable-docs
	run libffi-build make -j"$J"
	run libffi-install make DESTDIR="$SYS" install

	log "  glib $GLIB_VER"
	unpack "glib-$GLIB_VER.tar.xz"
	cat > cross.txt <<-EOF
	[binaries]
	c = '$T-gcc'
	ar = '$T-ar'
	strip = '$T-strip'
	pkg-config = 'pkg-config'
	[built-in options]
	c_args = ['-Os', '-m3', '-I$SYS/usr/include']
	c_link_args = ['-L$SYS/usr/lib', '-Wl,-rpath-link,$SYS/usr/lib']
	[properties]
	sys_root = '$SYS'
	pkg_config_libdir = '$SYS/usr/lib/pkgconfig'
	[host_machine]
	system = 'linux'
	cpu_family = 'sh4'
	cpu = 'sh3'
	endian = 'little'
	EOF
	# nofallback: never download subprojects (meson would fetch a pcre2 with JIT)
	run glib-configure meson setup _b --cross-file cross.txt --prefix=/usr --buildtype=minsize \
		--wrap-mode=nofallback -Dtests=false -Dintrospection=disabled -Dnls=disabled \
		-Dselinux=disabled -Dxattr=false -Dlibmount=disabled -Dman-pages=disabled \
		-Ddocumentation=false -Dsysprof=disabled -Dglib_debug=disabled -Dlibelf=disabled \
		-Dinstalled_tests=false
	run glib-build ninja -C _b
	run glib-install env DESTDIR="$SYS" meson install -C _b --no-rebuild

	log "  mc $MC_VER"
	unpack "mc-$MC_VER.tar.xz"
	# interpreter paths go into mc's scripts: the target's, not those of the build machine
	run mc-configure env CFLAGS="$CFLAGS $BOOL" PERL="/usr/bin/env perl" PYTHON="/usr/bin/env python3" \
		RUBY="/usr/bin/env ruby" ./configure --host=$T --prefix=/usr \
		--sysconfdir=/etc --disable-nls --without-x --with-gpm-mouse --with-screen=ncurses \
		--with-ncurses-includes="$SYS/usr/include" --with-ncurses-libs="$SYS/usr/lib" \
		--disable-vfs-sftp --disable-doxygen-doc
	# mc prints its configure arguments (build paths) in "mc --configure-options"
	sed -i 's|^#define MC_CONFIGURE_ARGS .*|#define MC_CONFIGURE_ARGS ""|' config.h
	run mc-build make -j"$J"
	run mc-install make DESTDIR="$PKG" install
}
