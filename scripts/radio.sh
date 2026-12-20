# The internet radio player (src/radio): libmad for MP3, BearSSL for https, and the
# console font with Cyrillic.
# shellcheck shell=bash

stage_radio() {
	local O=$WORK/radio MAD=$SRC/libmad-$LIBMAD_VER BR=$SRC/bearssl-$BEARSSL_VER
	local CC="$T-gcc -m3 -O2 -fomit-frame-pointer -ffunction-sections -DNDEBUG" f
	rm -rf "$O" "$MAD" "$SRC/libmad"; mkdir -p "$O/mad" "$O/br"

	log "  libmad $LIBMAD_VER"
	unpack "libmad-$LIBMAD_VER.tar.gz" libmad       # unpacks to libmad/ without the version
	cd "$SRC"; mv libmad "$MAD"; cd "$MAD"
	run libmad-patch patch -p1 -i "$TOP/src/radio/libmad-sh3.patch"
	# what its CMakeLists.txt does with mad.h.in
	local v=${LIBMAD_VER//./ }
	# shellcheck disable=SC2086
	set -- $v
	sed -e '/^#cmakedefine/d' -e 's/@SIZEOF_INT@/4/' -e "s/@CMAKE_PROJECT_VERSION_MAJOR@/$1/" \
		-e "s/@CMAKE_PROJECT_VERSION_MINOR@/$2/" -e "s/@CMAKE_PROJECT_VERSION_PATCH@/$3/" mad.h.in > mad.h
	for f in bit fixed frame huffman layer12 layer3 stream synth timer; do
		run "libmad-$f" $CC -w -DFPM_SH3 -DOPT_SPEED -I. -c "$f.c" -o "$O/mad/$f.o"
	done

	log "  BearSSL $BEARSSL_VER"
	unpack "bearssl-$BEARSSL_VER.tar.gz"
	run bearssl-build sh -c "find src -name '*.c' | xargs -P$J -I{} sh -c \
		'$CC -w -Iinc -Isrc -c {} -o $O/br/\$(basename {} .c).o'"
	"$T-ar" rcs "$O/libbearssl.a" "$O"/br/*.o

	log "  radio"
	cd "$TOP/src/radio"
	run radio $CC -Wall -DFPM_SH3 -I"$MAD" -I"$BR/inc" -I"$SYS/usr/include" -s -o "$O/radio" radio.c \
		"$O"/mad/*.o "$O/libbearssl.a" -L"$SYS/usr/lib" -Wl,--gc-sections -lncursesw
	ls -l "$O/radio"
}
