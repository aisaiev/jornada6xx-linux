#!/bin/bash
# Build Linux for the HP Jornada 680/690 from source.
#
#   ./build.sh              all stages
#   ./build.sh kernel       one stage (and nothing else)
#   ./build.sh -f rootfs    rebuild a stage even if it was already done
#
# Stages, in order:
#   fetch      download and check all source tarballs
#   toolchain  binutils + GCC (sh3-linux-musl, -m3) + musl
#   busybox    static BusyBox (initramfs and rootfs)
#   packages   ncurses, nano, dialog, htop, dropbear, sftp-server, glib (+deps), mc
#   radio      internet radio player with libmad and BearSSL
#   opkg       the package manager
#   kernel     Linux for the 690 and the 680, with the initramfs built in
#   rootfs     our programs as packages (out/packages) and rootfs.img (ext4)
#   card       out/card/: everything that goes on the CF card
#   release    out/release/: archives for a GitHub release (only when asked for, RELEASE=v1.0)
#
# Everything is built under ./build (override with WORK=...), results go to ./out.
set -euo pipefail

TOP=$(cd "$(dirname "$0")" && pwd)
WORK=${WORK:-$TOP/build}
OUT=${OUT:-$TOP/out}
DL=${DL:-$WORK/dl}
SRC=$WORK/src
STAMPS=$WORK/stamps
T=sh3-linux-musl
TC=$WORK/toolchain              # cross compiler prefix
SYS=$TC/$T                      # target sysroot (musl, headers, libraries)
J=${J:-$(nproc)}
export PATH=$TC/bin:$WORK/venv/bin:$PATH

. "$TOP/scripts/versions.sh"
. "$TOP/scripts/common.sh"
for s in toolchain busybox packages radio opkg kernel ipk rootfs card release; do
	. "$TOP/scripts/$s.sh"
done

ALL_STAGES="fetch toolchain busybox packages radio opkg kernel rootfs card"
FORCE=0
[ "${1:-}" = "-f" ] && { FORCE=1; shift; }
STAGES=${*:-$ALL_STAGES}

mkdir -p "$WORK" "$OUT" "$DL" "$SRC" "$STAMPS"
check_host_tools
for s in $STAGES; do
	case " $ALL_STAGES release " in *" $s "*) ;; *) die "unknown stage: $s" ;; esac
	if [ $FORCE = 0 ] && [ -f "$STAMPS/$s" ]; then
		log "stage $s: already done (use -f to rebuild)"
		continue
	fi
	log "stage $s"
	"stage_$s"
	touch "$STAMPS/$s"
done
log "done; results in $OUT"
