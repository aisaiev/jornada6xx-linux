#!/bin/sh -e
# A package from a folder: ./mkipk.sh DIR OUT -> OUT/NAME_VERSION_ARCH.ipk
# DIR/control describes it, DIR/root holds the files, DIR/{postinst,prerm,conffiles...} are optional
D=$(cd "$1" && pwd); mkdir -p "$2"; O=$(cd "$2" && pwd)
f() { sed -n "s/^$1: *//p" "$D/control"; }
N=$(f Package)_$(f Version)_$(f Architecture).ipk
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
tarz() { tar c --format=gnu --sort=name --owner=0 --group=0 --numeric-owner --mtime=@${SOURCE_DATE_EPOCH:-0} "$@" | gzip -9n; }
sz=$(du -sb --apparent-size "$D/root" | cut -f1)
mkdir "$W/c"; sed "/^Description:/i Installed-Size: $sz" "$D/control" > "$W/c/control"
for s in preinst postinst prerm postrm; do if [ -f "$D/$s" ]; then install -m 755 "$D/$s" "$W/c/"; fi; done
if [ -f "$D/conffiles" ]; then cp "$D/conffiles" "$W/c/"; fi
tarz -C "$W/c" . > "$W/control.tar.gz"
# without an entry for the root folder itself: opkg makes an empty name of it and fails to upgrade
(cd "$D/root" && find . -mindepth 1 -print0 | LC_ALL=C sort -z > "$W/list")
tarz -C "$D/root" --no-recursion --null -T "$W/list" > "$W/data.tar.gz"
echo 2.0 > "$W/debian-binary"
rm -f "$O/$N"; (cd "$W" && ar rcD "$O/$N" debian-binary control.tar.gz data.tar.gz)
ls -l "$O/$N"
