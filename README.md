# Linux for the HP Jornada 680/690

English | [Українська](README.uk.md)

A current Linux kernel (7.3) and a small BusyBox and musl system for the HP Jornada 680 and 690
handheld PCs (Hitachi SH7709A CPU, SuperH SH3 architecture).
Linux is started from Windows CE by the `hpcboot` loader and runs from a CF card.
Windows CE in ROM is left untouched: press Reset to go back to it. Linux does take over all of
the RAM, though, so anything Windows CE keeps in memory (files, settings) is lost.

The project was inspired by [e1z0/jornada-linux](https://github.com/e1z0/jornada-linux) (Jornada 720, ARM),
but everything else is different on the 6xx: the CPU, the kernel and the boot loader.

![HP Jornada 690 with a Cisco Wi-Fi card running Linux 7.3, a weather forecast on its screen](docs/images/jornada690-wifi.jpg)

*A Jornada 690 showing the weather it fetched over Wi-Fi with a Cisco Aironet 350 card. Below: the internet radio player, htop and Midnight Commander.*

<p>
  <img src="docs/images/radio.png" width="98.5%" alt="Internet radio player on the Jornada console">
  <img src="docs/images/htop.png" width="49%" alt="htop on the Jornada console">
  <img src="docs/images/mc.png" width="49%" alt="Midnight Commander on the Jornada console">
</p>

## What works

| What | 690 | Notes |
|---|---|---|
| Booting with hpcboot | ✅ | `hpcboot-sh3.exe` from NetBSD 10.1; the 680 needs an uncompressed kernel |
| Settings in menus | ✅ | `jornada-config`, also on the icon beside the screen ([usage](docs/usage.md#settings)) |
| Starting by itself | ✅ | `autostart on`: after a Reset straight into Linux, without a touch ([how](docs/install.md#starting-by-itself)) |
| Memory | ✅ | 690: 32 MB at `0x0d000000`; 680: 16 MB at `0x0c000000` ([hardware](docs/hardware.md#memory)) |
| 640×240 screen, console | ✅ | `hitfb`, 16-bit colour, 80×30 text console |
| Keyboard | ✅ | keymap fixed by a patch; Ukrainian layout on Alt + Shift ([usage](docs/usage.md#ukrainian-layout)); Fn gives the printed symbols <code>~ &#96; { } [ ]</code>, PgUp/PgDn/Home/End, brightness, volume and screenshots ([usage](docs/usage.md#the-fn-key-and-brightness)) |
| Touchscreen | ✅ | can be a mouse in the settings, `mc`, `htop` and the radio ([usage](docs/usage.md#touchscreen)); the [icons beside it](docs/usage.md#the-icons-beside-the-screen) work too |
| CF card | ✅ | `pata_platform`; the root filesystem is `rootfs.img` on the card |
| Serial port | ✅ | 115200 8N1, console and login |
| Clock (RTC) | ✅ | fixed by a patch; without a CR2032 battery the time comes from the network |
| PCMCIA, Ethernet | ✅ | D-Link DE-660CT (NE2000, `pcnet_cs`); DHCP or a static address |
| Wi-Fi | ✅ | Cisco Aironet 350 (`airo_cs`), open and WEP networks only, no WPA ([usage](docs/usage.md#wi-fi)) |
| SSH, SFTP | ✅ | dropbear (keys only) + `sftp-server` from OpenSSH |
| Programs | ✅ | mc, nano, htop, wavplay, BusyBox |
| Package manager | ✅ | `opkg` installs and updates programs from [jornada6xx-packages](https://github.com/aisaiev/jornada6xx-packages) ([usage](docs/usage.md#installing-and-updating-programs)) |
| Internet radio | ✅ | `radio`: MP3 stations over http and https, with the Radio Browser directory ([usage](docs/usage.md#internet-radio)) |
| Battery | ✅ | `apm` shows mains or battery, charging and the percentage (from the voltage, so a rough one); the time left is not known |
| Sound | ✅ | 8-bit DAC, 8–44 kHz, volume on Fn + `,` and `.`, `wavplay` ([hardware](docs/hardware.md#sound)) |
| On/off button | ✅ | turns the screen and backlight off and on (`/etc/acpi/power`) |
| Sleep / suspend | ❌ | hangs while suspending devices ([hardware](docs/hardware.md#sleep)) |
| IrDA | ❓ | not tested yet |
| Jornada 680 | ✅ | boot, Ethernet, Wi-Fi, SSH, sound, on/off button, Fn, brightness and contrast, the icons beside the screen, battery, reboot, serial port, memtest; about 11 MB left for programs |

## Quick start

1. Take a CF card of 512 MB to 2 GB and format it as **FAT16** (Windows CE 2.11 cannot read FAT32).
   A larger card needs a partition of at most 2 GB, see [installing](docs/install.md#the-card).
2. Download `jornada6xx-linux-…-card.zip` from [Releases](https://github.com/aisaiev/jornada6xx-linux/releases) and unpack it to the root of the card,
   or build everything yourself (`./build.sh`, see [building](docs/building.md)) and copy `out/card/`.
3. Optionally add `jornada.cfg` (network settings) and `authorized_keys` (SSH keys) next to them.
4. On the Jornada, run `hpcboot-sh3.exe`, choose the kernel `jornada690.elf` (`jornada680.elf` on the 680) and the platform
   **HP Jornada 690** (or 680), then press **Boot** and **Yes**.

More: [installing and booting](docs/install.md), [usage](docs/usage.md).

## Documentation

- [Installing and booting](docs/install.md)
- [Usage: login, network, programs](docs/usage.md)
- [Hardware: memory, ports, what works and how](docs/hardware.md)
- [Building from source](docs/building.md)
- [Kernel patches](docs/kernel-patches.md)
- [Debugging](docs/debugging.md)

## How it fits together

```
Windows CE ── hpcboot-sh3.exe ── jornada690.elf (kernel + built-in initramfs)
                                      │  /init: mounts the CF card, attaches rootfs.img (loop, ext4)
                                      ▼
                                 rootfs.img: BusyBox, musl, mc, nano, htop, dropbear …
                                      │  settings from the CF card: jornada.cfg, authorized_keys
```

## Credits

- [OpenADK](https://openadk.org) (Waldemar Brodkorb): the first working Linux on the 690 in 2025,
  and the source of the correct memory address.
- Artur Rojek: the HD6446x PCMCIA socket driver (`kernel/patches/0004-*`).
- Benjamin Reed, Javier Achirica, Jean Tourrilhes and the other `airo` authors: the Cisco Aironet
  Wi-Fi card driver (`kernel/patches/0008-*`).
- NetBSD/hpcsh: the `hpcboot` loader.
- Kristoffer Ericson and JLime: the old `linux-hpc` branches and the `shlo` loader.

## License

[GPL-2.0-only](LICENSE), like the Linux kernel itself. Patch `0004` is by Artur Rojek, also GPL-2.0.
The programs built into the image (BusyBox, musl, mc, dropbear and others) have their own licenses.

## Trademarks

This is a hobby project. It is not affiliated with or endorsed by HP, Microsoft or any other company named here.
HP, Jornada, Windows and the other names are trademarks of their owners.
