# Files for a GitHub release, in out/release/ (not part of the default build):
#   *-card.zip       contents of the CF card plus the licenses, nothing to build
#   *-sources.tar    this repository and the source tarballs of everything in the card zip
#   SHA256SUMS
# Version: RELEASE=v1.0 ./build.sh -f release
# shellcheck shell=bash

RELEASE=${RELEASE:-dev}

# component|license|license file in the unpacked source (empty: licenses/<component>.txt here)
LICENSES=(
"linux-$LINUX_VER|GPL-2.0-only|COPYING LICENSES/preferred/GPL-2.0"
"busybox-$BUSYBOX_VER|GPL-2.0-only|LICENSE"
"musl-$MUSL_VER|MIT|COPYRIGHT"
"ncurses-$NCURSES_VER|X11|COPYING"
"nano-$NANO_VER|GPL-3.0-or-later|COPYING"
"dialog-$DIALOG_VER|LGPL-2.1|COPYING"
"htop-$HTOP_VER|GPL-2.0-or-later|COPYING"
"mc-$MC_VER|GPL-3.0-or-later|COPYING"
"glib-$GLIB_VER|LGPL-2.1-or-later|COPYING"
"pcre2-$PCRE2_VER|BSD-3-Clause|LICENCE.md"
"dropbear-$DROPBEAR_VER|MIT and others|LICENSE"
"openssh-$OPENSSH_VER|BSD and others (sftp-server)|LICENCE"
"zlib-$ZLIB_VER|Zlib|LICENSE"
"libffi-$LIBFFI_VER|MIT|LICENSE"
"libmad-$LIBMAD_VER|GPL-2.0-or-later|COPYING"
"bearssl-$BEARSSL_VER|MIT|LICENSE.txt"
"opkg-$OPKG_VER|GPL-2.0-or-later|COPYING"
"libarchive-$LIBARCHIVE_VER|BSD-2-Clause and others|COPYING"
"gpm-$GPM_VER|GPL-2.0-or-later|COPYING"
"gcc-$GCC_VER|GPL-3.0 with the runtime library exception (libgcc)|COPYING.RUNTIME"
)

stage_release() {
	local R=$OUT/release N=jornada6xx-linux-$RELEASE W=$WORK/release
	command -v zip >/dev/null || die "missing host tool: zip"
	rm -rf "$R" "$W"; mkdir -p "$R" "$W/card/LICENSES" "$W/$N-sources/tarballs"

	# nothing from the build machine may end up in a public image
	local bad
	bad=$(grep -rlaF -e "$HOME" -e "$TOP" -e "@$(uname -n)" "$WORK/rootfs-root" "$WORK/initramfs-root" \
		"$WORK/kernel-690/vmlinux" "$WORK/kernel-680/vmlinux" || true)
	[ -z "$bad" ] || die "build machine paths or host name found in: $bad"
	[ ! -s "$WORK/rootfs-root/root/.ssh/authorized_keys" ] || die "authorized_keys in the image is not empty"
	[ -z "$(ls "$WORK/rootfs-root/etc/dropbear")" ] || die "SSH host keys in the image"

	log "  licenses"
	local entry name lic files f L=$W/card/LICENSES
	{
		echo "Components of this release and their licenses. Sources: $N-sources.tar"
		echo "next to this archive, https://github.com/aisaiev/jornada6xx-linux"
		echo
	} > "$L/README.txt"
	cp "$TOP/LICENSE" "$L/jornada6xx-linux.txt"
	printf '%-24s %s\n' jornada6xx-linux GPL-2.0-only >> "$L/README.txt"
	for entry in "${LICENSES[@]}"; do
		IFS='|' read -r name lic files <<<"$entry"
		for f in $files; do cat "$SRC/$name/$f"; echo; done > "$L/$name.txt"
		printf '%-24s %s\n' "$name" "$lic" >> "$L/README.txt"
	done
	cp "$TOP/licenses/hpcboot.txt" "$L/hpcboot.txt"
	printf '%-24s %s\n' "hpcboot (NetBSD 10.1)" BSD-2-Clause >> "$L/README.txt"
	sed -i 's/$/\r/' "$L"/*.txt

	log "  $N-card.zip"
	cp --sparse=always "$OUT"/card/* "$W/card/"
	(cd "$W/card" && zip -q -9 -r "$R/$N-card.zip" .)

	log "  $N-sources.tar"
	mkdir "$W/$N-sources/jornada6xx-linux"
	(cd "$TOP" && git ls-files -co --exclude-standard -z | tar c --null -T - ) | tar x -C "$W/$N-sources/jornada6xx-linux"
	for entry in "${SOURCES[@]}"; do
		f=${entry%%|*}
		case $f in binutils-*|gcc-*) continue ;; esac     # build tools, not shipped
		ln "$DL/$f" "$W/$N-sources/tarballs/$f" 2>/dev/null || cp "$DL/$f" "$W/$N-sources/tarballs/$f"
	done
	tar cf "$R/$N-sources.tar" --owner=0 --group=0 --numeric-owner -C "$W" "$N-sources"

	(cd "$R" && sha256sum -- * > SHA256SUMS)
	rm -rf "$W"
	ls -l "$R"
}
