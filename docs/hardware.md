# HP Jornada 680/690 hardware and Linux

English | [Українська](uk/hardware.md)

| | 680 | 690 |
|---|---|---|
| CPU | Hitachi SH7709A, 133 MHz (SH3, little endian, no FPU) | same |
| RAM | 16 MB | 32 MB |
| Companion chip | Hitachi HD64461: LCD, PCMCIA, some of the GPIO | same |
| Screen | 640×240, 16-bit | same |
| Slots | CompactFlash Type I, PC Card Type II | same |
| Windows CE | HPC Pro (2.11) | HPC Pro (2.11) |

The kernel reports the CPU as `SH7729`, which is normal for the SH7709A.

## Memory

**On the 690 the RAM is not where it seems to be.** Addresses `0x0d000000–0x0dffffff` mirror
`0x0c000000–0x0cffffff` (the same 16 MB chip), and the second chip is at `0x0e000000`.
So the 32 MB without repeats are `0x0d000000–0x0effffff`:

```
CONFIG_MEMORY_START=0x0d000000
CONFIG_MEMORY_SIZE=0x02000000
```

With the "obvious" `0x0c000000` + 32 MB the kernel boots and even works for as long as programs fit
in the lower pages, and then silently overwrites itself (kernel panics in random places, with user
program data in the registers). `tools/memtest.c` checks for this.

On the 680 (16 MB) the memory starts at `0x0c000000` and there is no mirroring (memtest of 4 and
6 MB passes). Programs on the 680 get about 11 MB, of which about 4.8 MB is still
available after boot with Wi-Fi and one SSH session.

## hpcboot on the 680

On the 680 hpcboot crashes in Windows CE ("exception code 40/60", a TLB miss) before handing over
control if the kernel is compressed (such a kernel is loaded at +8 MB). A small test program at the
same address works, and so does an uncompressed kernel (from the start of RAM, `0x8c000000`,
5.8 MB). That is why the 680 kernel is built uncompressed; hpcboot then says "no symbol and/or
string table (not fatal)", which is harmless.

The peripheral clock (Pclk) is 22.11 MHz (`CONFIG_SH_PCLK_FREQ=22110000`), verified by comparing the
Jornada's clock with a PC.

## Serial ports

| Device | Address | What it is |
|---|---|---|
| `ttySC0` | `0xfffffe80` | SCI |
| `ttySC1` | `0xa4000150` | SCIF: the external connector (sync cable), console |
| `ttySC2` | `0xa4000140` | IrDA |

hpcboot sets the SCIF to 19200 and prints the banner `--------HPCBOOT--------`.

## What works and how

| Device | Driver | State |
|---|---|---|
| Screen | `hitfb` | works, `/dev/fb0`, 80×30 console |
| Keyboard | `jornada680_kbd` | works; keymap fixed for the US keyboard |
| Touchscreen | `hp680_ts_input` | works, raw values of about 0–1023 (X to the right, Y down); a mouse on the console through `gpm` |
| CF | `pata_platform` | works (PIO) |
| PC Card | `hd6446x_pcc` (OpenADK patch) | works with the D-Link DE-660CT (`pcnet_cs`) |
| Wi-Fi | `airo_cs` (patch 0008) | Cisco AIR-PCM350, firmware 5.60.21: 11 Mbit/s, WEP; over SSH about 200 KB/s to the Jornada and 260–290 KB/s from it (690 and 680) |
| RTC | `rtc-sh` | works with a patch |
| Timer | `sh_tmu` | works |
| Battery | `hp6x0_apm` (patch 0012) | `apm`, `/proc/apm`: the percentage is linear in the voltage (ADC channel 3, 630 empty, 910 full); mains on PJDR bit 4, charging on PLDR bit 5, both 0 when on; the charger raises the voltage, so it reads higher then; the time left is not known |
| Backlight | `hp680_bl` | `bright`, Fn + `-`/`=`; level 1–255 (DAC channel DA0); the range of the lamp itself is small, as in Windows CE |
| Contrast | `hp680_bl` | `contrast`; level 0–15, pins 6..3 of port B of the HD64461 |
| On/off button | `hp6x0_apm` (patch 0006) | `KEY_POWER` event; `acpid` runs `/etc/acpi/power` |
| Sound | `sh_dac_audio` (patches 0005, 0015) | works: 8-bit DAC, 8000–44100 Hz, timer TMU2; `volume`, Fn + `,`/`.` |
| IrDA | `sh-sci` | not tested |

## Sound

Sound goes through channel 1 of the CPU's DAC (`DADR1`); bit 0 of `GPADR` in the HD64461 turns the
speaker on (0 = on). DAC channel 0 is the backlight brightness, leave it alone. The DAC has no buffer
and no clock of its own: every sample (8-bit unsigned) has to be written at exactly the right moment,
and any unevenness is heard as a rasp.

- The stock kernel driver armed a high-resolution timer for every sample (8000 times a second), and
  on a 133 MHz SH3 that could not keep up: the system hung and the sound came out as noise.
- With a timer channel of its own (TMU2) and an ordinary interrupt it played, but with a rasp: Linux on
  the SH3 does not nest interrupts, so a sample waited for whatever the kernel was doing, up to 120 µs.
- Now (patch 0005) the DAC has **interrupt level 15 to itself**. "Interrupts off" in the kernel means
  level 14, so nothing holds this one off. It is handled in 26 instructions right at the interrupt
  vector: write a sample, advance the pointer, return. The sound is clean, also while the CF card and
  the network are busy.

Share of the CPU left for programs while playing: 90% at 8000 Hz, 88% at 22050 Hz, 86% at 44100 Hz.
The kernel is built tickless (`NO_HZ_IDLE`) with `HZ=100`.

If loud notes rasp and quiet ones do not, it is the speaker: that is how one old Jornada 680 sounds with
the same code that is clean on a 690. Turn it down with `wavplay -v`.

**What did not work: DMA.** The DMA controller has a compare match timer (CMT, `0xa4000070`) that can
pace it, so it can feed the DAC with no CPU at all (`CHCR.RS` = `0xf`; the module is stopped at boot,
bit 4 of `STBCR2` at `0xffffff88`). It sounds just as clean, but while it runs the CPU now and then
reads wrong data from RAM, and within seconds the kernel crashes. Longer bus idle cycles (`WCR1`) and
keeping the CPU out of sleep did not help; the cause is unknown.

## Sleep

The on/off button raises interrupt IRQ0. The old `hp6x0_apm` driver was meant to request sleep on
it, but did nothing because of a bug (`if (!APM_DISABLED)`, where that is the constant 1). Patch 0006
turns the button into an ordinary `KEY_POWER` key; BusyBox `acpid` reacts to it by running
`/etc/acpi/power`, which turns off the screen (`/sys/class/graphics/fb0/blank`) and the backlight
(`bl_power`); the next press turns them back on. The CPU keeps running meanwhile.

Real sleep (`echo mem > /sys/power/state`) hangs. Step by step (`/sys/power/pm_test`), `freezer` and
`devices` pass and `platform` does not: the system stops after the normal suspend of devices, in the
`suspend_late`/`noirq` phase, before it ever reaches the CPU sleep code (`mach-hp6xx/pm.c`, 2006).
The serial console goes silent at that moment too, so the exact place has not been found yet.

## Keyboard

Fn (scancode 47) is `KEY_FN`. While it is held (patch 0007) the keys give the symbols printed on them
in black: `1` `~`, `2` `` ` ``, `P` `{`, `\` `}`, `;` `[`, `'` `]`, left shift Caps Lock. The driver
holds Shift by itself where the symbol needs it. The arrows give PgUp, PgDn, Home and End (on the keys
these are printed in yellow, the colour of `alt`, but Alt + ←/→ switches consoles in Linux), and `-`
and `=` give `KEY_BRIGHTNESSDOWN`/`UP`, which `acpid` catches
(`/etc/acpi.map`, `/etc/acpid.conf`) to run `bright -` / `bright +`. In the same way
`,` and `.` give `KEY_VOLUMEDOWN`/`UP` for `volume -` / `volume +`,
and Backspace gives `KEY_PRINT` for `screenshot`.

The `jornada680_kbd` table came from a model with a Japanese layout. Fixed for the US keyboard
(scancode → key): 56 Ctrl, 52 Windows (Meta), 60 `/`, 97 `\`, 0–2 (icons 9–11 of the top row) F9–F11.
Icons 1–8 are F1–F8, `esc` is Esc.

## Known quirks

- Without a CR2032 battery the RTC starts from 1999-01-01 after a reset.
- BusyBox `devmem` misreads SH3 registers at `0xffffxxxx` (they are not mapped through `/dev/mem`);
  registers at `0xa4xxxxxx` read correctly.
- The hpcboot banner is always at 19200, the kernel is at 115200.
