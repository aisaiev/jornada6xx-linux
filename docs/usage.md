# Usage

English | [Українська](uk/usage.md)

## Logging in

- **On the Jornada itself**: a shell is already open on the screen (root, no password).
- **Over the serial port**: the same, 115200 8N1.
- **SSH**: only with a key listed in `authorized_keys` on the card:

  ```bash
  ssh root@192.168.1.90
  scp file root@192.168.1.90:/root/
  ```

  A handy entry for `~/.ssh/config`:

  ```
  Host jornada
  HostName 192.168.1.90
  User root
  HostKeyAlias jornada
  CheckHostIP no
  ControlMaster auto
  ControlPath ~/.ssh/cm-%r@%h:%p
  ControlPersist 8h
  ```

  `HostKeyAlias` ties the host key to the Jornada rather than to the IP address (the network card
  may move to other machines). `ControlMaster` keeps one connection open: you enter the key's
  passphrase once, and after that `ssh` and `scp` open instantly.
- **SFTP** works (`sftp`, or `sftp://jornada` in file managers).

The SSH host key is created on the first boot and stored in `rootfs.img`.

## Network

The PC Card shows up as `eth0`. Without `IP=` in `jornada.cfg` the address comes from DHCP, with
`IP=` it is static. Once the network is up, `timesync` gets the time from `pool.ntp.org` and writes
it to the RTC.

Without a CR2032 battery the RTC starts from 1999 after a reset; with no network, set the time by hand:

```bash
date -s '2026-12-16 12:00:00' && hwclock -w -u
```

### Changing the card while running

PC Cards can be swapped without a reset (tried with a D-Link DE-660CT replaced by a Cisco Aironet 350):
take the card out, wait a few seconds and insert the other one. The network comes up by itself,
`network: eth0 …` appears on the screen. The same goes for a card inserted only after Linux has started.
For Wi-Fi, the settings [below](#wi-fi) must be in `jornada.cfg`.

## Wi-Fi

A Cisco Aironet 340/350 PC Card in place of the wired one. Settings in `jornada.cfg`:

```
WIFI_SSID=name
WIFI_KEY=0123456789
WIFI_IP=192.168.2.90/24
WIFI_GATEWAY=192.168.2.1
WIFI_DNS=192.168.2.1
```

- `WIFI_KEY` is a WEP key, 10 or 26 hex digits. Leave the line out for an open network.
- Without `WIFI_IP` the address, the gateway and the DNS server all come from DHCP.
- `WIFI_GATEWAY` and `WIFI_DNS` go with `WIFI_IP`, for a Wi-Fi network separate from the wired one. Without
  them `GATEWAY` and `DNS` of the wired card are used, which is enough when both are in the same network.

```bash
wifi            # status and signal
wifi scan       # networks in range (drops the link for a moment; "wep" also marks WPA networks)
wifi up         # connect again
```

**WEP is cracked in minutes, and the card cannot do WPA with this driver.** Turn such a network on
only while you use it and, if you can, keep it separate from your home network. SSH does its own
encryption.

## Programs

| Command | What it is |
|---|---|
| `mc` | Midnight Commander; `mcedit`, `mcview` |
| `nano` | editor |
| `htop` | processes, memory |
| `wavplay file.wav` | plays WAV files (8/16-bit, mono/stereo, 8000–44100 Hz; 22050 is the best choice for the 8-bit DAC); `-v 40` sets the volume in percent; `-r 8000 file.raw` for raw 8-bit mono |
| `radio` | internet radio, see [below](#internet-radio) |
| `jornada-config` | settings in menus, see [below](#settings) |
| `opkg` | installs and updates programs, see [below](#installing-and-updating-programs) |
| `apm` | mains or battery, and how full the battery is |
| `screenshot` | saves a picture of the screen on the card, see [below](#pictures-of-the-screen) |
| `autostart` | start Linux by itself after a Reset, see [installing](install.md#starting-by-itself) |
| `jinfo` | hardware report in `/tmp/jinfo.txt` and in `JINFO.TXT` on the card |
| BusyBox | `vi`, `less`, `wget`, `nc`, `ping`, `ip`, `ntpd`, `hwclock`, `devmem` … |

The F keys on the Jornada keyboard are the icons of the top row: the first eight are F1–F8, icons
9–11 are F9–F11. The arrows arrive as numeric keypad keys (KP8/2/4/6), which are ordinary arrows on
the console. `del` is KPDOT. For `fn` see [below](#the-fn-key-and-brightness).

## Settings

![jornada-config on a Jornada 690](images/jornada-config.png)

The icon at the top beside the screen or the command `jornada-config` opens the settings: addresses,
Wi-Fi, brightness, contrast, the number of consoles, the volume, autostart, the kernel log, the serial port, the touchscreen, the time
zone, the clock and updates. Choose with the arrows and Enter, Tab goes to the buttons, Esc goes back. With the [touchscreen](#touchscreen) switched on, touch works too. Programs on
the other consoles keep running.

Everything is kept in `jornada.cfg` on the card, so you can edit that file as well. The time zone is
`TIMEZONE=`, with a name like `Europe/Kyiv`; the names are in `/usr/share/jornada/timezones`. Without it
the clock shows UTC.

`Reboot` there, or the command `reboot`, restarts the Jornada. Its ROM prints "exception event code 160" and
"cold boot", which is normal, and Windows CE starts as after a Reset. With autostart on, Linux follows by
itself; take the network card out first, as for a Reset.

The serial port has a command line at 115200 baud. `SERIAL=0` in `jornada.cfg` (System Options → Serial port) frees
`/dev/ttySC1` for other programs from the next start on; serious errors of the kernel still go there.

The Wi-Fi card cannot tell WPA networks from WEP ones. The list marks both as protected, but only WEP works.

## Touchscreen

The stylus can work as a mouse in programs that know one. This is off at first, because it takes a little
memory; switch it on in System Options → Touchscreen (`TOUCH=1` in `jornada.cfg`). Then:

- `jornada-config`: a touch chooses a line, a double touch opens it; the buttons take a touch as well;
- `mc`: a double touch opens a file or a folder, the menu at the top and the keys 1–10 at the bottom work too;
- `htop`: a touch chooses a process or presses a button at the bottom;
- `radio`: see [below](#internet-radio).

On the command line a touch does nothing.

If the touches miss, choose System Options → Touchscreen → Calibrate and touch the middle of four crosses,
holding the stylus there for about half a second. The result is `TOUCH_LIMITS=` in `jornada.cfg`; delete that
line to return to the default. The icons beside the screen work
without it too.

## Installing and updating programs

To update, choose `Update` in the [settings](#settings). It also offers to bring back your programs after a
new `rootfs.img`. To install and remove programs use `opkg`; it gets them from
[jornada6xx-packages](https://github.com/aisaiev/jornada6xx-packages) over the network:

```
opkg update            get the list of packages
opkg list              what there is
opkg install doom      install
opkg upgrade           bring everything installed up to date
opkg remove doom       remove
opkg restore           install again what the card remembers
```

- `radio`, `wavplay`, `jornada-tools` (the settings, the small commands, the console fonts) and `opkg` itself
  are packages too, already installed, so `opkg upgrade` updates them without a new `rootfs.img`.
  The kernel and the other programs come with a new release only.
- A new `rootfs.img` is a fresh system. `opkg` keeps the names of the programs you installed in `packages.txt`
  on the card, so `opkg restore` or `Update` brings them back. Files on the card stay.
- Without a network copy an `.ipk` file to the card: `opkg install /mnt/cf/packages/doom_*.ipk`.
- The list of packages is signed, and `opkg` refuses it if the signature is wrong. The keys are in
  `/etc/opkg/keys`, the address in `/etc/opkg/opkg.conf`.
- GitHub shows a new package a few minutes late. If a download fails, repeat `opkg update` a little later.

## Internet radio

![The player on a Jornada 690](images/radio.png)

`radio` looks and works like [cliamp](https://github.com/bjarneo/cliamp). The first start opens the
list of sources: countries, genres and the most popular stations from the
[Radio Browser](https://www.radio-browser.info) directory. Later it opens the list you left.

| Key | What it does |
|---|---|
| ↑ ↓, Enter | choose; open a list or play a station |
| Esc | between the playlist and the sources |
| Space | stop, play again |
| `+` `-` | volume |
| `n` `p` | next, previous station |
| `/` | search stations by name, in Cyrillic too; in the lists of countries and genres, find a row |
| `f` | add the station to "My stations"; twice on one of yours removes it. On a country: make it yours, it gets its own row among the sources |
| `q` | quit |

With the [touchscreen](#touchscreen) switched on: touch a station to choose it and once more to play it, move the
stylus up or down the list to scroll, touch the volume bar to set it. The keys in the bottom line can be touched too.

"My stations" are the file `radio.txt` on the card. You can write it by hand, one station per line:
`name | address`; lines with `#` are skipped. The player reads it when it starts.

- Only MP3 stations work, the directory lists no others. Some stations in it do not answer.
- The certificate of an `https` station is not checked: do not take it for a secure connection.
- A station takes about 45–55% of the CPU of a 690, 320 kbit/s over https about 70%.
- The small speaker cannot play bass, it only rattles, so everything below about 250 Hz is cut.
- `radio http://…` starts with that address; `radio -n http://…` plays without the screen.

## Memory

On the 690 about 27 MB is left for programs; some 5 MB of it is in use (with mc and SSH), the rest is file cache.
On the 680 it is about 11 MB, so better not to run several large programs at once. There is no swap.

## Files on the card from Linux

The FAT partition of the card is mounted at `/mnt/cf`. `rootfs.img` on it is the system itself:
do not change or delete it from Linux.

## The on/off button

Turns the screen and the backlight off; another press turns them on again. This is not sleep: the
CPU keeps running, and so do the network and SSH. What the button does is up to the
`/etc/acpi/power` script.

## The icons beside the screen

| Icon | What it does |
|---|---|
| settings (top) | opens the [settings](#settings) |
| ▲▲, ▼▼ | PgUp, PgDn in mc, nano, the radio and other programs; they repeat while held |
| two windows (bottom) | the next console |

Each console has a command line of its own: play the radio on one, keep notes in nano on another. There
are three; `SCREENS=2` in `jornada.cfg` makes it two, up to 6 are possible. It takes effect at the next start.

## The Fn key and brightness

| Fn + | Gives |
|---|---|
| `1`, `2` | `~`, `` ` `` |
| `3`, `4` | `£`, `€` |
| `P`, `\` | `{`, `}` |
| `;`, `'` | `[`, `]` |
| left shift | Caps Lock |
| ctrl | Num Lock: the numeric keypad below, on and off |
| ↑, ↓, ←, → | PgUp, PgDn, Home, End |
| `-`, `=` | darker, brighter |
| `,`, `.` | quieter, louder |
| Backspace | a [picture of the screen](#pictures-of-the-screen) |

The symbols are the ones printed on the keys in black, like `fn` itself. Num Lock
turns the right half of the keyboard into the keypad printed there in small letters:

```
7 8 9 0        7 8 9 /
 Y U I O   →    4 5 6 *
  H J K L        1 2 3 -
   N M , .        0 , . +
```

```bash
bright          # current level, 1–255
bright 64       # set it
bright +        # brighter (bright - for darker)
```

Fn and the [settings](#settings) go through 10 of these levels, with steps about even to the eye.

`BRIGHTNESS=64` in `jornada.cfg` on the card sets the level at boot; without it the level left by
Windows CE stays. The range of the backlight itself is small (it is the same in Windows CE).

The contrast has 16 levels, `contrast` shows and sets it in the same way: `contrast 12`, `contrast +`.
More is lighter. `CONTRAST=12` in `jornada.cfg` sets it at boot.

```bash
volume          # current volume, 0–100 percent
volume 40       # set it
volume +        # louder (volume - for quieter)
```

The volume counts for everything that plays, on top of the volume a program has itself. `VOLUME=70` in
`jornada.cfg` sets it at boot; without it that is 100. Very quiet sound is a little coarse: the DAC has 8 bits.

## Pictures of the screen

**Fn + Backspace** saves what is on the screen, in any program: the console, mc, links, games. The backlight
blinks when the picture is taken. It is a PNG file in the folder `screenshots` on the card, named by the date and
the time.

```bash
screenshot              # the same from the command line, also over SSH
screenshot 5            # in 5 seconds: time to go to another console
screenshot 5 /tmp/a.png # with a name of its own
```

The key needs the kernel of v2.3 or later; the command works with older ones too.

## Ukrainian layout

**Alt + Shift** switches between the Latin and the Ukrainian layout, on the Jornada's own screen and
keyboard. The letters are where they are on a PC; the Jornada has no keys for `[` and `]`, so:

| Letter | Key |
|---|---|
| х | `\`, next to з |
| ї | Fn + і, or Fn + `'` |
| ґ | Fn + г |
| ' | Fn + `2` |
| . and , | `/`, with Shift for the comma |

The signs on Shift + digits are the Ukrainian ones as well: `! " № ; % : ? * ( )`. Ctrl + C and the like
work in both layouts. Caps Lock does not affect Cyrillic. Nothing on the screen tells which layout is on; each
console has its own.

Over SSH the layout of your PC counts, not this one. To make your own layout, edit `src/mkkeymap.py`.

## Shutting down

```bash
sync
```

and Reset. The ext4 file system in the image has a journal and survives a reset, but `sync` saves
recovery time.
