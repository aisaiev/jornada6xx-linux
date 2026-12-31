# opkg, the package manager: static libarchive, BearSSL (from the radio stage) for the
# signatures, downloads with the wget of BusyBox.
# shellcheck shell=bash

stage_opkg() {
	local O=$WORK/opkg o off= fl="-Os -m3 -ffunction-sections -fdata-sections"
	rm -rf "$O"; mkdir -p "$O"
	local cross=(-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=sh "-DCMAKE_C_COMPILER=$T-gcc"
		-DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib
		"-DCMAKE_FIND_ROOT_PATH=$O/sys;$SYS" -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER
		-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY
		-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY -DBUILD_SHARED_LIBS=OFF)

	log "  libarchive $LIBARCHIVE_VER"
	unpack "libarchive-$LIBARCHIVE_VER.tar.xz"
	for o in NETTLE MBEDTLS OPENSSL LIBB2 LZ4 LZO LZMA ZSTD BZip2 LIBXML2 EXPAT WIN32_XMLLITE \
		PCREPOSIX PCRE2POSIX CNG TAR CPIO CAT UNZIP XATTR ACL ICONV TEST WERROR; do
		off="$off -DENABLE_$o=OFF"
	done
	# shellcheck disable=SC2086
	run libarchive-configure cmake -S . -B "$O/libarchive" "${cross[@]}" "-DCMAKE_C_FLAGS=$fl" $off -DENABLE_ZLIB=ON
	run libarchive-build cmake --build "$O/libarchive" -j"$J"
	run libarchive-install env DESTDIR="$O/sys" cmake --install "$O/libarchive"

	log "  opkg $OPKG_VER"
	unpack "opkg-$OPKG_VER.tar.gz"
	run opkg-patch patch -p1 -i "$TOP/ipk/opkg/0001-rsa-signatures.patch"
	# WITH_SHA256 has to be given to the compiler too, its CMakeLists.txt forgets that
	run opkg-configure env PKG_CONFIG_LIBDIR="$O/sys/usr/lib/pkgconfig:$SYS/usr/lib/pkgconfig" PKG_CONFIG_SYSROOT_DIR= \
		cmake -S . -B "$O/build" "${cross[@]}" \
		"-DCMAKE_C_FLAGS=$fl -DWITH_SHA256=1 -DWITH_BEARSSL=1 -I$SRC/bearssl-$BEARSSL_VER/inc -I$O/sys/usr/include" \
		"-DCMAKE_EXE_LINKER_FLAGS=-Wl,--gc-sections -L$O/sys/usr/lib" \
		"-DCMAKE_C_STANDARD_LIBRARIES=$SYS/usr/lib/libz.a $WORK/radio/libbearssl.a" \
		-DSTATIC_LIBOPKG=ON -DWITH_XZ=OFF -DWITH_CURL=OFF -DWITH_SSLCURL=OFF -DWITH_SHA256=ON \
		-DUSE_SOLVER_LIBSOLV=OFF -DWITH_GPGME=OFF
	run opkg-build cmake --build "$O/build" -j"$J"
	"$T-strip" -o "$O/opkg" "$O/build/src/opkg"
	ls -l "$O/opkg"
}
