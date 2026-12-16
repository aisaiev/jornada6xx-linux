# Helpers shared by the build stages.
# shellcheck shell=bash

log() { printf '\033[1m>>> %s\033[0m\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

# Run a noisy command with its output in $WORK/logs/<name>.log; show the tail on failure.
run() {
	local name=$1; shift
	mkdir -p "$WORK/logs"
	if ! "$@" >"$WORK/logs/$name.log" 2>&1; then
		tail -30 "$WORK/logs/$name.log" >&2
		die "$name failed, full log: $WORK/logs/$name.log"
	fi
}

check_host_tools() {
	local missing=
	for t in gcc g++ make flex bison bc cpio rsync curl tar xz bzip2 perl python3 \
		ninja cmake pkg-config fakeroot mke2fs e2fsck tic infocmp sha256sum file; do
		command -v $t >/dev/null || missing="$missing $t"
	done
	[ -z "$missing" ] || die "missing host tools:$missing"
}

# Unpack $DL/<tarball> into $SRC (fresh copy) and cd into it.
unpack() {
	local file=$1 dir=${2:-}
	[ -n "$dir" ] || dir=${file%.tar.*}     # every tarball here unpacks to <name-version>/
	rm -rf "${SRC:?}/$dir"
	tar xf "$DL/$file" -C "$SRC"
	cd "$SRC/$dir"
}

stage_fetch() {
	local entry file url sum
	for entry in "${SOURCES[@]}"; do
		IFS='|' read -r file url sum <<<"$entry"
		if [ ! -f "$DL/$file" ]; then
			log "  download $file"
			curl -fL --retry 3 -o "$DL/$file.part" "$url"
			mv "$DL/$file.part" "$DL/$file"
		fi
		echo "$sum  $DL/$file" | sha256sum -c --quiet - || die "checksum mismatch: $file"
	done
	if [ ! -f "$DL/hpcboot-sh3.exe" ]; then
		log "  download hpcboot-sh3.exe"
		curl -fL --retry 3 -o "$DL/hpcboot-sh3.exe" "$HPCBOOT_URL"
	fi
	echo "$HPCBOOT_SHA512  $DL/hpcboot-sh3.exe" | sha512sum -c --quiet - || die "checksum mismatch: hpcboot-sh3.exe"
	if [ ! -x "$WORK/venv/bin/meson" ]; then
		log "  meson (Python venv in $WORK/venv)"
		python3 -m venv "$WORK/venv"
		"$WORK/venv/bin/pip" install -q meson
	fi
}

# Environment for building target packages against the sysroot.
target_env() {
	export CC=$T-gcc AR=$T-ar RANLIB=$T-ranlib STRIP=$T-strip NM=$T-nm
	export CFLAGS="-Os -m3" CPPFLAGS="-I$SYS/usr/include"
	# The cross compiler has no --with-sysroot: point ld at the libraries' dependencies.
	export LDFLAGS="-L$SYS/usr/lib -Wl,-rpath-link,$SYS/usr/lib"
	export PKG_CONFIG_LIBDIR=$SYS/usr/lib/pkgconfig:$SYS/usr/share/pkgconfig
	export PKG_CONFIG_SYSROOT_DIR=$SYS
}
