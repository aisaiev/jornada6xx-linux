# Збирання

[English](../building.md) | Українська (основна версія — англійська)

Усе збирається з вихідних кодів одним скриптом на звичайному Linux-ПК (x86_64):

```bash
./build.sh
```

Результат — `out/card/`, вміст для кореня CF-картки. Повне збирання з нуля займає
близько 20–40 хвилин (найдовше — GCC) і ~6 ГБ місця в `build/`.

## Що потрібно на ПК

gcc, g++, make, flex, bison, bc, cpio, rsync, curl, tar, xz, bzip2, perl, python3 (з venv),
ninja, cmake, pkg-config, fakeroot, e2fsprogs (`mke2fs -d`), ncurses (`tic`, `infocmp`), file,
а також бібліотеки для збирання GCC: gmp, mpfr, mpc.

Arch Linux:

```bash
sudo pacman -S --needed base-devel flex bison bc cpio rsync curl python ninja cmake fakeroot e2fsprogs ncurses gmp mpfr libmpc
```

Debian/Ubuntu:

```bash
sudo apt install build-essential flex bison bc cpio rsync curl xz-utils bzip2 python3-venv ninja-build cmake pkg-config fakeroot e2fsprogs ncurses-bin file libgmp-dev libmpfr-dev libmpc-dev
```

Meson ставиться сам, у `build/venv`.

## Етапи

```bash
./build.sh              # усі етапи; уже зроблені пропускаються
./build.sh kernel       # лише один етап
./build.sh -f rootfs    # перезібрати етап
```

| Етап | Що робить | Скрипт |
|---|---|---|
| `fetch` | завантажує й перевіряє (SHA-256) архіви, `hpcboot-sh3.exe`, meson | `scripts/common.sh`, `scripts/versions.sh` |
| `toolchain` | binutils + GCC (`sh3-linux-musl`, `-m3`), заголовки ядра, musl | `scripts/toolchain.sh` |
| `busybox` | статичний BusyBox | `scripts/busybox.sh` |
| `packages` | gpm, ncurses, nano, htop, dropbear, sftp-server, zlib, pcre2, libffi, glib, mc | `scripts/packages.sh` |
| `radio` | радіоплеєр із libmad і BearSSL | `scripts/radio.sh` |
| `opkg` | менеджер пакетів із libarchive | `scripts/opkg.sh` |
| `kernel` | ядро з патчами для 690 і 680, initramfs усередині | `scripts/kernel.sh` |
| `rootfs` | наші програми як пакети в `out/packages/` і `rootfs.img`, де їх уже встановлено (ext4, 256 МБ, `ROOTFS_SIZE=…`) | `scripts/ipk.sh`, `scripts/rootfs.sh` |
| `card` | `out/card/` | `scripts/card.sh` |
| `release` | архіви для релізу на GitHub у `out/release/`; лише на вимогу: `RELEASE=v1.0 ./build.sh -f release` | `scripts/release.sh` |

Журнали кожного кроку — у `build/logs/`.

## Структура репозиторію

```
build.sh               головний скрипт
scripts/               етапи збирання, версії й контрольні суми
kernel/patches/        патчі до Linux 7.3 (git format-patch)
kernel/configs/        hp690_defconfig, hp680_defconfig
initramfs/             /init (монтує rootfs.img з CF) і аварійна оболонка
rootfs/                наші файли системи: /etc, скрипти старту
ipk/                   наші пакети: opkg, radio, wavplay і jornada-tools (jornada-config, wifi, bright …)
card/                  файли для кореня картки: приклад jornada.cfg, README.TXT
src/                   наші маленькі програми для Jornada (wavplay, volume, screenshot) і src/radio: радіоплеєр,
                       консольний шрифт для нього і патч libmad; src/touch: калібрування (tscal)
                       і патчі для gpm та dialog
licenses/              тексти ліцензій, яких немає в архівах вихідних кодів (hpcboot)
tools/                 утиліти для ПК: консоль через порт, заливання файлів, memtest; mkipk.sh робить пакет
docs/                  документація (українська — в docs/uk/)
```

Змінити систему: правте файли в `rootfs/` або `ipk/` і `./build.sh -f rootfs card`. Після зміни пакета
підніміть `Version` у його `ipk/…/control`, інакше `opkg upgrade` її не побачить.
Змінити ядро: патч у `kernel/patches/` або конфіг у `kernel/configs/`, потім
`./build.sh -f kernel card`.

## Пастки, на які ми вже наступили

- **GCC 15 на хості з GCC 16** не збирається з типовими C23/C++20: потрібні
  `CFLAGS=-std=gnu17` і `CXXFLAGS=-fno-char8_t` (є в `toolchain.sh`).
- **Тулчейн без sysroot**: при лінкуванні програм проти спільних бібліотек потрібен
  `-Wl,-rpath-link,$SYS/usr/lib`, інакше `ld` не знаходить залежності бібліотек.
- **pcre2 через autotools** при встановленні перелінковує бібліотеку проти `/usr/lib` ПК,
  тому — CMake з `CMAKE_FIND_ROOT_PATH`.
- **glib**: meson без `--wrap-mode=nofallback` сам завантажує pcre2 з JIT, а JIT для SuperH немає.
- **curses.h**, зібраний компілятором C23, не підключає `<stdbool.h>`; програмам на ncurses
  додається `-include stdbool.h`.
- **dropbear** з `-fPIE -pie` на цьому тулчейні падає одразу при запуску → `--disable-harden`.
- **ext4 на loop поверх FAT**: loop не вміє `WRITE_ZEROES`, тож таблиці inode обнуляються
  одразу при створенні образу (`lazy_itable_init=0`).
