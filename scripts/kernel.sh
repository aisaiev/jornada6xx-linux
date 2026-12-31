# Linux for the Jornada 690 and 680: patched tree, built-in initramfs (BusyBox + /init
# that boots rootfs.img from the CF card), ELF for hpcboot (compressed for the 690,
# uncompressed for the 680).
# shellcheck shell=bash

# Build the initramfs tree and a gen_init_cpio list for it (owner root, device nodes).
make_initramfs() {
	local R=$WORK/initramfs-root
	rm -rf "$R"; mkdir -p "$R"
	cp -a "$WORK/busybox/." "$R/"
	rm -f "$R/linuxrc"
	cp -a "$TOP/initramfs/." "$R/"
	install -D -m 755 "$TOP/ipk/jornada-tools/root/usr/bin/jinfo" "$R/usr/bin/jinfo"
	python3 - "$R" "$WORK/initramfs.list" <<-'EOF'
	import os, sys
	src, out = sys.argv[1], sys.argv[2]
	lines = ['dir /dev 755 0 0', 'nod /dev/console 600 0 0 c 5 1', 'nod /dev/null 666 0 0 c 1 3']
	for d in ('proc', 'sys', 'mnt', 'mnt/cf', 'newroot', 'root'):
	    lines.append('dir /%s 755 0 0' % d)
	lines.append('dir /tmp 1777 0 0')
	for root, dirs, files in os.walk(src):
	    rel = os.path.relpath(root, src)
	    rel = '' if rel == '.' else '/' + rel
	    for name in sorted(dirs) + sorted(files):
	        p, full = rel + '/' + name, os.path.join(root, name)
	        if os.path.islink(full):
	            lines.append('slink %s %s 777 0 0' % (p, os.readlink(full)))
	        elif os.path.isdir(full):
	            if p.lstrip('/') not in ('dev', 'proc', 'sys', 'mnt', 'tmp', 'root'):
	                lines.append('dir %s 755 0 0' % p)
	        else:
	            lines.append('file %s %s %o 0 0' % (p, full, os.stat(full).st_mode & 0o7777))
	open(out, 'w').write('\n'.join(lines) + '\n')
	EOF
}

stage_kernel() {
	log "  linux $LINUX_VER + patches"
	unpack "linux-$LINUX_VER.tar.xz"
	local p
	for p in "$TOP"/kernel/patches/*.patch; do
		patch -p1 -s < "$p" || die "patch failed: $(basename "$p")"
	done
	local KSRC=$SRC/linux-$LINUX_VER

	make_initramfs

	# a fixed name instead of user@host of the build machine in the version banner
	export KBUILD_BUILD_USER=build KBUILD_BUILD_HOST=jornada6xx-linux

	local m K
	for m in 690 680; do
		log "  kernel for Jornada $m"
		K=$WORK/kernel-$m
		mkdir -p "$K"
		sed "s|@INITRAMFS_LIST@|$WORK/initramfs.list|" "$TOP/kernel/configs/hp${m}_defconfig" > "$K/.config"
		run "kernel-$m-config" make -C "$KSRC" ARCH=sh CROSS_COMPILE=$T- O="$K" olddefconfig
		run "kernel-$m-build" make -C "$KSRC" ARCH=sh CROSS_COMPILE=$T- O="$K" -j"$J" vmlinux zImage
		if [ $m = 680 ]; then
			# hpcboot on the 680 (16 MB) crashes in Windows CE ("exception code 40/60",
			# TLB miss) before it jumps into a compressed kernel loaded at +8 MB;
			# the uncompressed kernel, loaded at the start of RAM, boots fine.
			"$T-strip" -o "$OUT/jornada$m.elf" "$K/vmlinux"
		else
			cp "$K/arch/sh/boot/compressed/vmlinux" "$OUT/jornada$m.elf"
		fi
		cp "$K/.config" "$OUT/config-$m"
	done
	ls -l "$OUT"/jornada6?0.elf
}
