# Installing and booting

English | [Українська](uk/install.md)

## What you need

- An HP Jornada 690 or 680 with Windows CE.
- A CF card of 512 MB to 2 GB (the system image takes 256 MB). Larger cards work only with a
  partition of at most 2 GB, the limit of FAT16.
- A card reader for the PC.
- Recommended: the RS232 sync cable and a USB-RS232 adapter (console at 115200), and a network
  PC Card (tested: D-Link DE-660CT and the Cisco Aironet 350 Wi-Fi card; it must be a 16-bit card,
  NE2000 compatible if it is Ethernet; CardBus cards will not work).

## The card

Windows CE 2.11 on the 690 cannot read FAT32, so the card needs a single **FAT16** partition.

Linux (put your card's device in place of `/dev/sdX`, check it with `lsblk`; everything on the card
will be erased):

```bash
sudo sfdisk --part-type /dev/sdX 1 6
sudo mkfs.fat -F 16 -n JORNADA /dev/sdX1
```

Windows: "Format" → file system FAT (not FAT32).

**Cards larger than 2 GB**: Windows does not offer FAT for them, so make one partition of 2000 MB and
leave the rest of the card unused.

- Windows: Disk Management → delete the card's volume → New Simple Volume, 2000 MB, file system FAT.
  Make sure you picked the card and not another disk.
- Linux (erases the card):

  ```bash
  echo ',2000M,6' | sudo sfdisk --wipe always /dev/sdX
  sudo mkfs.fat -F 16 -n JORNADA /dev/sdX1
  ```

Unpack `jornada6xx-linux-…-card.zip` from [Releases](https://github.com/aisaiev/jornada6xx-linux/releases) to the root of the card, or copy the
contents of `out/card/` there if you built the system yourself:

| File | What it is |
|---|---|
| `hpcboot-sh3.exe` | boot loader (NetBSD) |
| `jornada690.elf`, `jornada680.elf` | kernels |
| `rootfs.img` | the system, a 256 MB ext4 image |
| `jornada.cfg.example` | example settings |
| `README.TXT` | short reminder |

### Settings on the card

Personal settings live on the card, not in the image, so the image can be updated without losing
them. Both files are plain text and can be edited anywhere, Windows included.

`jornada.cfg` (copy it from `jornada.cfg.example`):

```
IP=192.168.1.90/24
GATEWAY=192.168.1.1
DNS=192.168.1.1
HOSTNAME=jornada
```

Without an `IP` line the address comes from DHCP. Separate several DNS servers with spaces.
Comments (`#`) must be on their own line: a line with a comment after the value is ignored.

Pick a static address outside your router's DHCP range.

`authorized_keys` holds your public SSH keys, one per line (the contents of `~/.ssh/id_ed25519.pub`).
SSH logins are by key only; without this file the SSH server runs but lets nobody in.

## First boot

1. **Back up your data from the Jornada (ActiveSync).** Windows CE keeps its files and settings in
   RAM, and Linux takes over all of the RAM: afterwards Windows CE starts from scratch, as after a
   full reset. Files on the CF card are kept.
2. If the sync cable is connected, Windows CE keeps opening the ActiveSync window.
   Close it (Cancel) or turn it off: Control Panel → Communications → PC Connection →
   clear "Allow connection with desktop computer when device is attached".
3. Insert the card. Windows CE shows it as `\Storage Card` or `\Storage Card2`.
4. Run `hpcboot-sh3.exe`:
   - drive: your card; kernel file: `jornada690.elf` (type it into the text field);
   - on the 680 the kernel is `jornada680.elf`;
   - platform: **HP Jornada 690** (or 680);
   - root file system: does not matter, the kernel ignores it.
5. **Boot**. The message "no symbol and/or string table in binary (not fatal)" is normal, press OK.
   The 680 kernel is uncompressed (5.8 MB), so its progress bar takes longer.
6. **Yes** in the "press yes to boot" window.

In 6–7 seconds the `root@jornada:~#` prompt appears on the screen and on the serial port.
To return to Windows CE press **Reset**; it starts from ROM with clean settings.
It is a good idea to run `sync` before the reset.

## Starting by itself

After one start by hand, run this in Linux:

```bash
autostart on        # or "autostart on 10" to wait 10 seconds; "autostart off" to undo
```

From then on a Reset leads to Linux without a single touch: Windows CE starts hpcboot, which counts
5 seconds and boots the kernel used last. Inserting the card on the Windows CE desktop does the same.

- **Take the network card out before the Reset**, with it inserted hpcboot does not start. Insert it
  when Linux is up, the network comes up by itself.
- **To get to Windows CE**, take the CF card out before the Reset. hpcboot opens before Windows CE has
  calibrated the screen, and pressing a key does not stop its countdown then. Hold **Shift** while you
  insert the card on the desktop, and hpcboot does not start.
- The setting belongs to one machine: hpcboot remembers one kernel and one model. Before you move the
  card to the other Jornada, run `autostart off` (or insert it there with Shift held). There, start
  hpcboot by hand, choose the kernel and the platform, and run `autostart on` again.

It works with `Autorun.inf`, described in HP's manual for the 680 and 690, and the timer of hpcboot.

## Serial console

115200 8N1, no flow control, the standard HP cable (no null modem needed).

```bash
minicom -D /dev/ttyUSB0 -b 115200
```

hpcboot prints its banner at 19200, so at 115200 it looks like a few bytes of garbage. That is normal.

## If something goes wrong

- **Nothing happens after Yes, the screen is stuck on hpcboot**: see [debugging](debugging.md).
- **`init: … staying in initramfs`**: the card or `rootfs.img` is missing, or the image cannot be
  mounted. You are in the BusyBox rescue shell; `jinfo` collects a hardware report and puts
  `JINFO.TXT` on the card.
- **SSH refuses you**: check `authorized_keys` on the card; it is copied into the system at every boot.
