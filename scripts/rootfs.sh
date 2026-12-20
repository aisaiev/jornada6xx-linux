# rootfs.img: BusyBox + musl + packages + the files in rootfs/, as an ext4 image
# that the initramfs mounts from \rootfs.img on the CF card (loop device).
# shellcheck shell=bash

ROOTFS_SIZE=${ROOTFS_SIZE:-256M}

stage_rootfs() {
	local R=$WORK/rootfs-root PKG=$WORK/pkgroot
	rm -rf "$R"; mkdir -p "$R"

	log "  assemble tree"
	cp -a "$WORK/busybox/." "$R/"
	rm -f "$R/linuxrc"
	mkdir -p "$R"/{dev,proc,sys,tmp,run,mnt/cf,root/.ssh,home,var/log,var/run,etc/dropbear,lib,usr/lib,usr/bin,usr/libexec,usr/share}

	# C library: musl's libc.so is also the dynamic loader
	"$T-strip" -o "$R/lib/libc.so" "$SYS/lib/libc.so"
	ln -sf libc.so "$R/lib/ld-musl-sh-nofpu.so.1"
	ln -sf /lib/ld-musl-sh-nofpu.so.1 "$R/usr/bin/ldd"

	# shared libraries the programs need
	local lib real
	for lib in libncursesw.so.6 libglib-2.0.so.0 libpcre2-8.so.0; do
		real=$(readlink -f "$SYS/usr/lib/$lib")
		"$T-strip" -o "$R/usr/lib/$(basename "$real")" "$real"
		[ "$(basename "$real")" = "$lib" ] || ln -sf "$(basename "$real")" "$R/usr/lib/$lib"
	done

	# programs
	local b
	for b in nano htop mc dialog; do "$T-strip" -o "$R/usr/bin/$b" "$PKG/usr/bin/$b"; done
	for b in mcedit mcview mcdiff; do ln -sf mc "$R/usr/bin/$b"; done
	"$T-strip" -o "$R/usr/bin/dropbearmulti" "$PKG/usr/bin/dropbearmulti"
	for b in dropbear dbclient dropbearkey scp ssh; do ln -sf dropbearmulti "$R/usr/bin/$b"; done
	"$T-strip" -o "$R/usr/libexec/sftp-server" "$PKG/usr/libexec/sftp-server"
	# our own small programs (src/)
	"$T-gcc" -Os -m3 -Wall -s -o "$R/usr/bin/wavplay" "$TOP/src/wavplay.c"
	cp "$WORK/radio/radio" "$R/usr/bin/"
	mkdir -p "$R/usr/share/consolefonts"
	python3 "$TOP/src/radio/mkfont.py" "$SRC/linux-$LINUX_VER/lib/fonts/font_pearl_8x8.c" "$R/usr/share/consolefonts/jornada.psf"
	python3 "$TOP/src/radio/mkfont.py" "$SRC/linux-$LINUX_VER/lib/fonts/font_pearl_8x8.c" "$R/usr/share/consolefonts/jornada-8x10.psf" tall
	mkdir -p "$R/usr/share/keymaps"
	python3 "$TOP/src/mkkeymap.py" "$SRC/linux-$LINUX_VER/drivers/tty/vt/defkeymap.c_shipped" "$R/usr/share/keymaps/jornada.bkeymap"
	cp -a "$PKG/usr/share/mc" "$R/usr/share/"
	cp -a "$PKG/usr/libexec/mc" "$R/usr/libexec/"
	cp -a "$PKG/etc/mc" "$R/etc/"
	mkdir -p "$R/usr/share/nano"
	for b in c sh nanorc python makefile patch xml html json default; do
		cp "$PKG/usr/share/nano/$b.nanorc" "$R/usr/share/nano/"
	done

	# terminal descriptions, compiled with the host's tic
	for b in vt100 vt102 vt220 xterm xterm-256color screen; do
		infocmp -x "$b" | tic -x -o "$R/usr/share/terminfo" - 2>/dev/null
	done

	# The console has no second screen to go back to, so programs left their last
	# one behind on exit: let them clear it instead (rmcup).
	{ infocmp -x linux; printf '\tsmcup=\\E[H\\E[J, rmcup=\\E[0m\\E[H\\E[J,\n'; } | tic -x -o "$R/usr/share/terminfo" - 2>/dev/null

	# our configuration and scripts
	cp -a "$TOP/rootfs/." "$R/"
	: > "$R/etc/resolv.conf"
	: > "$R/root/.ssh/authorized_keys"
	date -u +%s > "$R/etc/timestamp"     # lower bound for the clock, see /usr/sbin/timesync

	log "  rootfs.img ($ROOTFS_SIZE)"
	rm -f "$OUT/rootfs.img"
	# fakeroot: everything owned by root without running as root.
	# Zero the inode tables now: the loop device on top of a FAT file cannot
	# do WRITE_ZEROES for ext4's lazy init.
	fakeroot sh -c "chown -R 0:0 '$R' && chmod 700 '$R/root/.ssh' && chmod 600 '$R/etc/shadow' && \
		mke2fs -q -t ext4 -L jornada-root -m 0 -N 8192 \
		-E lazy_itable_init=0,lazy_journal_init=0 -d '$R' '$OUT/rootfs.img' $ROOTFS_SIZE"
	e2fsck -fn "$OUT/rootfs.img" | tail -1
}
