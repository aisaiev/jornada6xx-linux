# Source packages: name, version, URL and SHA-256 of the tarball.
# shellcheck shell=bash

LINUX_VER=7.3
BINUTILS_VER=2.45
GCC_VER=15.2.0
MUSL_VER=1.2.5
BUSYBOX_VER=1.37.0
NCURSES_VER=6.5
NANO_VER=8.3
HTOP_VER=3.4.1
DROPBEAR_VER=2025.88
OPENSSH_VER=10.2p1
ZLIB_VER=1.3.1
PCRE2_VER=10.45
LIBFFI_VER=3.5.2
GLIB_VER=2.84.4
MC_VER=4.8.33
DIALOG_VER=1.3-20260721
LIBMAD_VER=0.16.4
BEARSSL_VER=0.6
LIBARCHIVE_VER=3.8.12
OPKG_VER=0.10.0
GPM_VER=1.20.7

GNU=https://ftpmirror.gnu.org/gnu

# file|url|sha256
SOURCES=(
"linux-$LINUX_VER.tar.xz|https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-$LINUX_VER.tar.xz|87363c24f10e06321eb362765521094e94471f6bff8bce2d6b3e40f39f004953"
"binutils-$BINUTILS_VER.tar.xz|$GNU/binutils/binutils-$BINUTILS_VER.tar.xz|c50c0e7f9cb188980e2cc97e4537626b1672441815587f1eab69d2a1bfbef5d2"
"gcc-$GCC_VER.tar.xz|$GNU/gcc/gcc-$GCC_VER/gcc-$GCC_VER.tar.xz|438fd996826b0c82485a29da03a72d71d6e3541a83ec702df4271f6fe025d24e"
"musl-$MUSL_VER.tar.gz|https://musl.libc.org/releases/musl-$MUSL_VER.tar.gz|a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4"
"busybox-$BUSYBOX_VER.tar.bz2|https://busybox.net/downloads/busybox-$BUSYBOX_VER.tar.bz2|3311dff32e746499f4df0d5df04d7eb396382d7e108bb9250e7b519b837043a4"
"ncurses-$NCURSES_VER.tar.gz|$GNU/ncurses/ncurses-$NCURSES_VER.tar.gz|136d91bc269a9a5785e5f9e980bc76ab57428f604ce3e5a5a90cebc767971cc6"
"nano-$NANO_VER.tar.xz|$GNU/nano/nano-$NANO_VER.tar.xz|551b717b2e28f7e90f749323686a1b5bbbd84cfa1390604d854a3ca3778f111e"
"htop-$HTOP_VER.tar.xz|https://github.com/htop-dev/htop/releases/download/$HTOP_VER/htop-$HTOP_VER.tar.xz|904f7d4580fc11cffc7e0f06895a4789e0c1c054435752c151e812fead9f6220"
"dropbear-$DROPBEAR_VER.tar.bz2|https://matt.ucc.asn.au/dropbear/releases/dropbear-$DROPBEAR_VER.tar.bz2|783f50ea27b17c16da89578fafdb6decfa44bb8f6590e5698a4e4d3672dc53d4"
"openssh-$OPENSSH_VER.tar.gz|https://cdn.openbsd.org/pub/OpenBSD/OpenSSH/portable/openssh-$OPENSSH_VER.tar.gz|ccc42c0419937959263fa1dbd16dafc18c56b984c03562d2937ce56a60f798b2"
"zlib-$ZLIB_VER.tar.gz|https://github.com/madler/zlib/releases/download/v$ZLIB_VER/zlib-$ZLIB_VER.tar.gz|9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23"
"pcre2-$PCRE2_VER.tar.bz2|https://github.com/PCRE2Project/pcre2/releases/download/pcre2-$PCRE2_VER/pcre2-$PCRE2_VER.tar.bz2|21547f3516120c75597e5b30a992e27a592a31950b5140e7b8bfde3f192033c4"
"libffi-$LIBFFI_VER.tar.gz|https://github.com/libffi/libffi/releases/download/v$LIBFFI_VER/libffi-$LIBFFI_VER.tar.gz|f3a3082a23b37c293a4fcd1053147b371f2ff91fa7ea1b2a52e335676bac82dc"
"glib-$GLIB_VER.tar.xz|https://download.gnome.org/sources/glib/${GLIB_VER%.*}/glib-$GLIB_VER.tar.xz|8a9ea10943c36fc117e253f80c91e477b673525ae45762942858aef57631bb90"
"mc-$MC_VER.tar.xz|https://ftp.osuosl.org/pub/midnightcommander/mc-$MC_VER.tar.xz|cae149d42f844e5185d8c81d7db3913a8fa214c65f852200a9d896b468af164c"
"dialog-$DIALOG_VER.tgz|https://invisible-island.net/archives/dialog/dialog-$DIALOG_VER.tgz|62bdf59057d4f760a1cc2217827f07887b4a3eebf694c25eacd4803d2171cdc6"
"libmad-$LIBMAD_VER.tar.gz|https://codeberg.org/tenacityteam/libmad/releases/download/$LIBMAD_VER/libmad-$LIBMAD_VER.tar.gz|0f6bfb36c554075494b5fc2c646d08de7364819540f23bab30ae73fa1b5cfe65"
"bearssl-$BEARSSL_VER.tar.gz|https://bearssl.org/bearssl-$BEARSSL_VER.tar.gz|6705bba1714961b41a728dfc5debbe348d2966c117649392f8c8139efc83ff14"
"libarchive-$LIBARCHIVE_VER.tar.xz|https://github.com/libarchive/libarchive/releases/download/v$LIBARCHIVE_VER/libarchive-$LIBARCHIVE_VER.tar.xz|eee4c0cd98fd69ca77fa1d8aaca8fc5ecbb93551f3f577ab4fa81cee86faa950"
"opkg-$OPKG_VER.tar.gz|https://downloads.yoctoproject.org/releases/opkg/opkg-$OPKG_VER.tar.gz|4d099e010a5d262b34184fee4766bc60a8c7439741fb210aa11d51704afd04d1"
"gpm-$GPM_VER.tar.gz|https://github.com/telmich/gpm/archive/refs/tags/$GPM_VER.tar.gz|fa199e5c7745506df32ebe84d5454385cd6b82cc5036e9247763e41eb4983259"
)

# Boot loader from the NetBSD/hpcsh release (SH3 build), SHA-512 from NetBSD's SHA512 file.
HPCBOOT_URL=https://archive.netbsd.org/pub/NetBSD-archive/NetBSD-10.1/hpcsh/installation/hpcboot-sh3.exe
HPCBOOT_SHA512=bbbda6cb7c671816e07ac1ba9a05f57632f501019f9e7e2b3a373aa2b55bd56d600f7a6353fe433201284b0ff43908bc988f12568d95b251e8b89d5d5656b244
