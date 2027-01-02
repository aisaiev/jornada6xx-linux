# Kernel patches

English | [Українська](uk/kernel-patches.md)

All of them are against Linux 7.3, in `kernel/patches/`, in `git format-patch` format (the full
descriptions are in the files). They have not been sent to the mailing lists yet.

| Patch | What it fixes | Who is affected |
|---|---|---|
| `0001-serial-sh-sci-…` | `earlyprintk=sh-sci.N` hangs the kernel; the SH7709A loses every 9th byte on transmit | every SH with earlyprintk; SH3 SCIF |
| `0002-rtc-sh-…` | the RTC does not register on boards with a single IRQ; carry interrupt storm | SH7709, SH7720 and similar |
| `0003-Input-jornada680_kbd-…` | keymap for the US keyboard of the 690/680e | Jornada 680/690 |
| `0004-pcmcia-…` | PCMCIA socket driver for the HD6446x (by Artur Rojek, WIP from OpenADK) | Jornada 6xx, HP 620LX and others |
| `0005-ALSA-sh-dac_audio-…` | sound hung the system, and then rasped; the DAC gets an interrupt level of its own | Jornada 6xx |
| `0006-sh-hp6xx-…` | the on/off button did nothing; the backlight came up barely visible | Jornada 6xx |
| `0007-Input-jornada680_kbd-…` | Fn did nothing (it was `KEY_HANJA`); Fn layer: the printed symbols, PgUp/PgDn/Home/End, brightness | Jornada 680/690 |
| `0008-wifi-…` | brings back the driver for Cisco Aironet 340/350 Wi-Fi cards, removed from the kernel in 2023 | anyone with such a PC Card |
| `0009-sh-mm-…` | drops the old TLB entry before a new one is loaded; without it the machine can lock up at random | everyone with an SH-3 |
| `0010-Input-hp680_ts-…` | the four icons beside the screen did nothing; they are keys now | Jornada 680/690 |
| `0011-backlight-hp680_bl-…` | the contrast of the screen could not be set | Jornada 680/690 |
| `0012-sh-hp6xx-…` | the battery showed about a third when it was empty, mains were not seen | Jornada 680/690 |
| `0013-fbdev-bitblit-…` | text was not drawn once the console pans (from upstream, by Tingjie Zhong) | every fbdev driver that pans |
| `0014-fbdev-hitfb-…` | the console scrolled slowly | Jornada 6xx |
| `0015-ALSA-sh-dac_audio-…` | no volume control; now there is one for everything that plays | Jornada 6xx |
| `0016-Input-jornada680_kbd-…` | the volume on Fn + `,` and `.` | Jornada 680/690 |
| `0017-Input-jornada680_kbd-…` | a picture of the screen on Fn + Backspace (`KEY_PRINT`) | Jornada 680/690 |

## 0001: sh-sci

1. `sci_probe_earlyprintk()` does not set `port->dev`, while `sci_remap_port()` reads
   `port->dev->of_node`: a NULL pointer before the exception handlers are set up, so the kernel
   stops silently.
2. On the SH7709A the SCFDR counter shows 1 less than there really is while the FIFO drains, and the
   driver writes one byte too many into the 16-byte FIFO. Now one slot is always kept free on the
   SH3 SCIF.

## 0002: rtc-sh

1. Without DT the driver took the alarm IRQ only from resource 2; now it falls back to resource 0
   when that is missing.
2. `intc` routes all the RTC vectors (alarm, period, carry) to one IRQ, and `sh_rtc_read_time()`
   still enabled the carry interrupt although it no longer has a handler: "irq 36: nobody cared".
   The carry is now only polled.
3. The periodic interrupt and the flags left over from Windows CE are cleared before `request_irq()`.

## 0003: jornada680_kbd

Scancodes 56, 52, 60, 97, 0–2 → Ctrl, Meta, `/`, `\`, F9–F11 (see [hardware](hardware.md#keyboard)).

## 0004: hd6446x_pcc

Taken from [OpenADK](https://openadk.org) (`target/linux/patches/7.2.15`) as is.
The author marked it as unfinished; it works with the D-Link DE-660CT.

## 0005: sh_dac_audio

1. `SH_FAST_DAC_IRQ` (selected by the driver): "interrupts off" is IMASK 14 instead of 15
   (`asm/fast_dac.h`), and level 15 belongs to timer channel 2.
2. Its handler sits at the interrupt vector in `cpu/sh3/entry.S`. It can hit the kernel almost
   anywhere, so it uses only scratch registers of bank 1 and memory in P1 (no TLB misses), and never
   enters the kernel proper.
3. `handle_interrupt` reads `INTEVT` before it clears BL. Reading it later, as before, could pick up
   the code of the fast interrupt and lose the original one.
4. The driver is rewritten around this: it plays straight from the PCM buffer, counts the samples in
   `.ack`, and an hrtimer reports the periods to ALSA. The old path with an hrtimer per sample is gone.

Why this is needed, and why not DMA: [hardware](hardware.md#sound).

## 0006: the on/off button and the backlight

1. `hp6x0_apm` checked `!APM_DISABLED`, which is a constant from `apm_bios.h`, so the sleep request
   was never sent. Sleep hangs anyway, so the button is now an input device with `KEY_POWER`
   (with 300 ms of debouncing), and the system decides what to do.
2. `hp680_bl` set the brightness to 10 at start (barely visible); it now takes the one in `DADR0`.

## 0007: the Fn layer

Fn becomes `KEY_FN`; while it is held the keys give the symbols printed on them (`~`, `` ` ``, `{`,
`}`, `[`, `]`: there are no other keys for these) and Caps Lock on the left shift. `~`, `{` and `}`
need Shift on a US layout, so the driver presses it for them and releases it before the next key, or
fast typing would shift that one too. The arrows give PgUp/PgDn/Home/End, and `-` and `=` give
`KEY_BRIGHTNESSDOWN`/`UP` (there are no dedicated brightness keys). The code sent on press is
remembered, so the release matches it even if Fn was let go first. `£` and `€` are sent as AltGr + 3
and 4, and so is Fn with any letter (HP calls the key Fn or AltGr); `src/mkkeymap.py` makes the
keymap. Num Lock (Fn + ctrl) is handled in the driver: the arrows are keypad keys, and the Num Lock
of the console would turn them into digits. The driver also no longer reads past the end of the
table (144 positions are scanned, the table has 143).

## 0008: airo_cs

The `drivers/net/wireless/cisco` driver from Linux 6.6 (removed by commit 6853c70ba5ed), PC Card
only, adapted to 7.3: without the iwspy statistics and without `cfg80211` (it was needed only to
convert channel numbers but takes a lot of memory). Fixes a buffer overflow: the list of networks in
`BSSList` was written into 1 KB without a bounds check. The driver cannot do WPA, and the card itself
cannot do AES.

## 0009: the random lockup

Twice a Jornada 680 stopped within minutes: ping still answered, but no program ran, neither the
screen nor SSH. SysRq over the serial port (`dmesg -n 8` beforehand, then break and `p`) showed the
CPU in one and the same user memory access, faulting forever.

The TLB of the SH7709A happily holds two entries for one page (a test at boot confirmed it), and the
kernel did not remove the old one first, as it does on SH-4. If the CPU keeps using the old entry,
the fault never ends. A kernel with a counter caught it: in 11 minutes of heavy load there were 9
first writes to a clean page, and in 2 of them the CPU pointed at another way than that of the old
entry. With the patch the load ran for 12 minutes without a lockup.

## 0010: the icons beside the screen

The touch panel is wider than the LCD: on a 690 the screen ends at x = 958, and the icons read 981–988.
The driver reports them as `KEY_CONFIG`, `KEY_PAGEUP`, `KEY_PAGEDOWN` and `KEY_CYCLEWINDOWS`, from an input
device of their own, so that they repeat while held. What the pen has gone down on counts until it is
lifted, so a line drawn over the edge of the screen does not press an icon.

## 0011: the contrast

Four pins of port B of the HD64461 set it, 16 levels; which ones comes from the `j6x0lcd` driver of NetBSD.
`hp680_bl` offers it as `/sys/class/lcd/hp680-lcd/contrast` and leaves the level of Windows CE (11 on a
680 and a 690) alone. NetBSD says that larger values are blacker, but on both machines they are lighter.

## 0012: the battery

The machine switches off at about 630 on the ADC, and the driver took 486 for empty. The range and the port
bits for mains and charging come from the `j6x0pwr` driver of NetBSD. The "time left" was twice the ADC value
and is gone.

## 0013, 0014: scrolling

For every new line fbcon drew the changed text of the whole screen again. The video memory has 512 KB and
the screen needs 300, so with `CONFIG_FRAMEBUFFER_CONSOLE_LEGACY_ACCELERATION` the console moves the start of
the display and draws only the new line; the whole screen is drawn again about once in 21 lines.

1. 0013 is commit `06fccf840640` of mainline as is. Without it the lines below the first screen of the video
   memory stay empty.
2. The HD64461 can copy by itself, but needs 97 ms for the screen, more than drawing the text. 0014 stops
   `hitfb` from offering the copy, so fbcon pans.

On a 690, 25 KB of `ls -l` take 4.0 s instead of 23.3 s; a 680 needs 4.0 s too. Lines that are nearly the same are the one case that
got a little slower (1000 of them: 7.7 s instead of 6.5 s).

The visible part of `/dev/fb0` no longer always starts at offset 0; `/sys/class/graphics/fb0/pan` tells where
it is. A program that draws there has to set `yoffset` to 0 first (`FBIOPAN_DISPLAY`), as Doom and links do.

## 0015, 0016: the volume

Neither the DAC nor the amplifier can change the volume, so the driver does: the interrupt of 0005 looks every
sample up in a table of 256 levels, four instructions more per sample. A change is heard at once, also in
programs that know nothing of it. The table is filled by the ALSA control `Master Playback Volume` (0–100,
linear), which `volume` sets. Playing a file leaves 87 % of the CPU of a 690 free at 44100 Hz.

## Still worth doing

- Find the commits that broke earlyprintk and rtc-sh (for the `Fixes:` tags).
- Check the SCFDR behaviour against the SH7709A manual and test other SH3 chips with a SCIF.
- `CONFIG_MEMORY_START` in `hp6xx_defconfig` (`0x0d000000`, 4 MB): show the correct 32 MB for the 690.
