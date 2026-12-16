# Cross toolchain: binutils + GCC for sh3-linux-musl (SH3, -m3, little endian), then
# Linux UAPI headers and musl into the sysroot.
# shellcheck shell=bash

stage_toolchain() {
	log "  binutils $BINUTILS_VER"
	unpack "binutils-$BINUTILS_VER.tar.xz"
	mkdir -p _b && cd _b
	run binutils-configure ../configure --target=$T --prefix="$TC" --disable-nls \
		--disable-werror --disable-gdb --disable-gprofng --disable-sim
	run binutils-build make -j"$J"
	run binutils-install make install

	log "  gcc $GCC_VER (C only, no libc yet)"
	# Hosts with GCC 16 default to C23/C++20, which this GCC's own sources do not
	# build with (libcody: char8_t), hence the explicit host flags.
	unpack "gcc-$GCC_VER.tar.xz"
	mkdir -p _b && cd _b
	run gcc-configure env CFLAGS="-O2 -std=gnu17" CXXFLAGS="-O2 -fno-char8_t" ../configure --target=$T --prefix="$TC" \
		--with-cpu=m3 --with-endian=little --disable-multilib --enable-languages=c \
		--disable-shared --disable-threads --disable-libssp --disable-libgomp \
		--disable-libquadmath --disable-libatomic --disable-libsanitizer \
		--disable-decimal-float --disable-nls --without-headers --with-newlib
	run gcc-build make -j"$J" all-gcc all-target-libgcc
	run gcc-install make install-gcc install-target-libgcc

	log "  linux $LINUX_VER UAPI headers"
	unpack "linux-$LINUX_VER.tar.xz"
	run linux-headers make ARCH=sh O="$WORK/linux-headers" headers_install INSTALL_HDR_PATH="$SYS"

	log "  musl $MUSL_VER"
	unpack "musl-$MUSL_VER.tar.gz"
	run musl-configure env CC=$T-gcc CFLAGS="-Os -m3" ./configure --target=$T \
		--prefix="$SYS" --syslibdir="$SYS/lib"
	run musl-build make -j"$J"
	run musl-install make install

	"$T-gcc" --version | head -1
}
