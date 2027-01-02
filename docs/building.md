# Building

English | [Українська](uk/building.md)

Everything is built from source by one script on an ordinary Linux PC (x86_64):

```bash
./build.sh
```

The result is `out/card/`, the contents for the root of the CF card. A full build from scratch takes
about 20–40 minutes (GCC is the longest part) and some 6 GB of space in `build/`.

## What the PC needs

gcc, g++, make, flex, bison, bc, cpio, rsync, curl, tar, xz, bzip2, perl, python3 (with venv),
ninja, cmake, pkg-config, fakeroot, e2fsprogs (`mke2fs -d`), ncurses (`tic`, `infocmp`), file,
and the libraries for building GCC: gmp, mpfr, mpc.

Arch Linux:

```bash
sudo pacman -S --needed base-devel flex bison bc cpio rsync curl python ninja cmake fakeroot e2fsprogs ncurses gmp mpfr libmpc
```

Debian/Ubuntu:

```bash
sudo apt install build-essential flex bison bc cpio rsync curl xz-utils bzip2 python3-venv ninja-build cmake pkg-config fakeroot e2fsprogs ncurses-bin file libgmp-dev libmpfr-dev libmpc-dev
```

Meson is installed automatically, into `build/venv`.

## Stages

```bash
./build.sh              # all stages; finished ones are skipped
./build.sh kernel       # a single stage
./build.sh -f rootfs    # rebuild a stage
```

| Stage | What it does | Script |
|---|---|---|
| `fetch` | downloads and verifies (SHA-256) the archives, `hpcboot-sh3.exe`, meson | `scripts/common.sh`, `scripts/versions.sh` |
| `toolchain` | binutils + GCC (`sh3-linux-musl`, `-m3`), kernel headers, musl | `scripts/toolchain.sh` |
| `busybox` | static BusyBox | `scripts/busybox.sh` |
| `packages` | gpm, ncurses, nano, htop, dropbear, sftp-server, zlib, pcre2, libffi, glib, mc | `scripts/packages.sh` |
| `radio` | the radio player with libmad and BearSSL | `scripts/radio.sh` |
| `opkg` | the package manager with libarchive | `scripts/opkg.sh` |
| `kernel` | the patched kernel for the 690 and the 680, with the initramfs inside | `scripts/kernel.sh` |
| `rootfs` | our programs as packages in `out/packages/`, and `rootfs.img` with them installed (ext4, 256 MB, `ROOTFS_SIZE=…`) | `scripts/ipk.sh`, `scripts/rootfs.sh` |
| `card` | `out/card/` | `scripts/card.sh` |
| `release` | archives for a GitHub release in `out/release/`; only when asked for: `RELEASE=v1.0 ./build.sh -f release` | `scripts/release.sh` |

The logs of every step are in `build/logs/`.

## Repository layout

```
build.sh               main script
scripts/               build stages, versions and checksums
kernel/patches/        patches for Linux 7.3 (git format-patch)
kernel/configs/        hp690_defconfig, hp680_defconfig
initramfs/             /init (mounts rootfs.img from the CF card) and the rescue shell
rootfs/                our system files: /etc, startup scripts
ipk/                   our packages: opkg, radio, wavplay and jornada-tools (jornada-config, wifi, bright …)
card/                  files for the root of the card: example jornada.cfg, README.TXT
src/                   our own small programs for the Jornada (wavplay, volume, screenshot) and src/radio: the radio player,
                       its console font and the libmad patch; src/touch: the calibration (tscal) and
                       the patches for gpm and dialog
licenses/              license texts missing from the source tarballs (hpcboot)
tools/                 PC utilities: serial console, file upload, memtest; mkipk.sh makes a package
docs/                  documentation (Ukrainian version in docs/uk/)
```

To change the system, edit the files in `rootfs/` or `ipk/` and run `./build.sh -f rootfs card`. After a
change to a package raise `Version` in its `ipk/…/control`, otherwise `opkg upgrade` will not see it.
To change the kernel, add a patch to `kernel/patches/` or edit a config in `kernel/configs/`, then run
`./build.sh -f kernel card`.

## Traps we have already stepped into

- **GCC 15 on a host with GCC 16** does not build with the default C23/C++20: it needs
  `CFLAGS=-std=gnu17` and `CXXFLAGS=-fno-char8_t` (already in `toolchain.sh`).
- **A toolchain without a sysroot**: linking programs against shared libraries needs
  `-Wl,-rpath-link,$SYS/usr/lib`, otherwise `ld` cannot find the libraries' own dependencies.
- **pcre2 with autotools** relinks the library against the PC's `/usr/lib` on install, hence
  CMake with `CMAKE_FIND_ROOT_PATH`.
- **glib**: without `--wrap-mode=nofallback` meson downloads pcre2 with JIT by itself, and there is
  no JIT for SuperH.
- **curses.h** built with a C23 compiler does not include `<stdbool.h>`; ncurses programs get
  `-include stdbool.h`.
- **dropbear** with `-fPIE -pie` crashes right at start with this toolchain → `--disable-harden`.
- **ext4 on a loop device over FAT**: loop cannot do `WRITE_ZEROES`, so the inode tables are zeroed
  when the image is created (`lazy_itable_init=0`).
