# Our own programs as opkg packages: out/packages/*.ipk, and the same ones installed in
# rootfs.img, so that `opkg upgrade` can replace them later.
# Every package is a folder in ipk/: control, conffiles, and root/ with ready files.
# After a change to a package raise its Version in ipk/NAME/control.
# shellcheck shell=bash

# Copy the texts of the licenses into a package: ipk_license NAME file...
ipk_license() {
	local d=$WORK/ipk/$1/root/usr/share/licenses/$1 f; shift
	mkdir -p "$d"
	for f in "$@"; do cat "$f"; echo; done > "$d/COPYING"
}

make_ipks() {
	local I=$WORK/ipk n font=$SRC/linux-$LINUX_VER/lib/fonts/font_pearl_8x8.c
	rm -rf "$I" "$OUT/packages"; mkdir -p "$I" "$OUT/packages"
	cp -a "$TOP/ipk/." "$I/"
	mkdir -p "$I"/{radio,wavplay}/root/usr/bin "$I/opkg/root/usr/libexec"

	cp "$WORK/opkg/opkg" "$I/opkg/root/usr/libexec/"
	ipk_license opkg "$SRC/opkg-$OPKG_VER/COPYING" "$SRC/libarchive-$LIBARCHIVE_VER/COPYING" \
		"$SRC/bearssl-$BEARSSL_VER/LICENSE.txt" "$SRC/zlib-$ZLIB_VER/LICENSE"

	cp "$WORK/radio/radio" "$I/radio/root/usr/bin/"
	ipk_license radio "$TOP/LICENSE" "$SRC/bearssl-$BEARSSL_VER/LICENSE.txt"

	"$T-gcc" -Os -m3 -Wall -s -o "$I/wavplay/root/usr/bin/wavplay" "$TOP/src/wavplay.c"
	ipk_license wavplay "$TOP/LICENSE"

	local s=$I/jornada-tools/root/usr/share
	mkdir -p "$s"/{consolefonts,keymaps}
	python3 "$TOP/src/radio/mkfont.py" "$font" "$s/consolefonts/jornada.psf"
	python3 "$TOP/src/radio/mkfont.py" "$font" "$s/consolefonts/jornada-8x10.psf" tall
	python3 "$TOP/src/mkkeymap.py" "$SRC/linux-$LINUX_VER/drivers/tty/vt/defkeymap.c_shipped" "$s/keymaps/jornada.bkeymap"
	"$T-gcc" -Os -m3 -Wall -s -o "$I/jornada-tools/root/usr/sbin/tscal" "$TOP/src/touch/tscal.c"
	"$T-gcc" -Os -m3 -Wall -s -o "$I/jornada-tools/root/usr/bin/volume" "$TOP/src/volume.c"
	"$T-gcc" -Os -m3 -Wall -s -I"$SYS/usr/include" -L"$SYS/usr/lib" -o "$I/jornada-tools/root/usr/bin/screenshot" \
		"$TOP/src/screenshot.c" -l:libz.a
	ipk_license jornada-tools "$TOP/LICENSE" "$SRC/zlib-$ZLIB_VER/LICENSE"

	for n in "$I"/*/; do
		# whatever the umask of this PC is
		find "$n/root" -type d -exec chmod 755 {} +
		find "$n/root" -type f -exec chmod u=rwX,go=rX {} +
		"$TOP/tools/mkipk.sh" "$n" "$OUT/packages"
	done
}

# Put a package into the tree $2 and into opkg's records there, as `opkg install` would do
install_ipk() {
	local p=$1 R=$2 L=$2/var/lib/opkg n f
	mkdir -p "$L/info" "$L/lists"
	n=$(ar p "$p" control.tar.gz | tar xzO ./control | sed -n 's/^Package: //p')
	ar p "$p" data.tar.gz | tar xz -C "$R"
	ar p "$p" control.tar.gz | tar xz -C "$L/info" --transform "s|^\./|$n.|" --exclude=./
	ar p "$p" data.tar.gz | tar tz | sed 's|^\.||; s|/$||' | while IFS= read -r f; do
		if [ -L "$R$f" ]; then printf '%s\t0120777\t%s\n' "$f" "$(readlink "$R$f")"
		elif [ -d "$R$f" ]; then printf '%s\t040%s\n' "$f" "$(stat -c %a "$R$f")"
		else printf '%s\t0100%s\n' "$f" "$(stat -c %a "$R$f")"; fi
	done > "$L/info/$n.list"
	{
		grep -E '^(Package|Version|Depends|Architecture|Essential):' "$L/info/$n.control"
		echo "Status: install user installed"
		if [ -f "$L/info/$n.conffiles" ]; then
			echo "Conffiles:"
			while IFS= read -r f; do echo " $f $(md5sum < "$R$f" | cut -d' ' -f1)"; done < "$L/info/$n.conffiles"
		fi
		echo "Installed-Time: $(date +%s)"
		echo
	} >> "$L/status"
}
