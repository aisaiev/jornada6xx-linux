# out/card/: the files to copy to the root of a FAT16 CF card.
# shellcheck shell=bash

stage_card() {
	local C=$OUT/card
	rm -rf "$C"; mkdir -p "$C"
	cp "$DL/hpcboot-sh3.exe" "$C/"
	cp "$OUT/jornada690.elf" "$OUT/jornada680.elf" "$OUT/rootfs.img" "$C/"
	cp "$TOP/card/jornada.cfg.example" "$C/"
	cp "$TOP/card/README.TXT" "$C/"
	ls -l "$C"
}
