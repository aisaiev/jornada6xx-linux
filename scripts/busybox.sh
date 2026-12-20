# Static BusyBox, installed to $WORK/busybox (used by both the initramfs and the rootfs).
# shellcheck shell=bash

bb_make() { make ARCH=sh CROSS_COMPILE=$T- EXTRA_CFLAGS="-m3 -std=gnu17" "$@"; }

stage_busybox() {
	log "  busybox $BUSYBOX_VER"
	unpack "busybox-$BUSYBOX_VER.tar.bz2"
	run busybox-defconfig bb_make defconfig
	# static; tc does not build against current kernel headers;
	# the SHA hardware acceleration (x86 SHA-NI) does not build for other CPUs
	# show Cyrillic and the euro sign in the shell and in ls instead of "?"
	sed -i -e 's/^# CONFIG_STATIC is not set/CONFIG_STATIC=y/' \
	       -e 's/^CONFIG_TC=y/# CONFIG_TC is not set/' \
	       -e 's/^CONFIG_SHA1_HWACCEL=y/# CONFIG_SHA1_HWACCEL is not set/' \
	       -e 's/^CONFIG_SHA256_HWACCEL=y/# CONFIG_SHA256_HWACCEL is not set/' \
	       -e 's/^CONFIG_LAST_SUPPORTED_WCHAR=.*/CONFIG_LAST_SUPPORTED_WCHAR=12287/' .config
	run busybox-oldconfig bb_make oldconfig </dev/null
	run busybox-build bb_make -j"$J"
	rm -rf "$WORK/busybox"
	run busybox-install bb_make CONFIG_PREFIX="$WORK/busybox" install
	file "$WORK/busybox/bin/busybox" | cut -d, -f1-5
}
