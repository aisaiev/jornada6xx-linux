# Debugging

English | [Українська](uk/debugging.md)

## Utilities in `tools/`

| File | What it does |
|---|---|
| `jcmd.py 'command'` | runs a command on the Jornada over the serial port and prints only its output |
| `jput.py file /path` | uploads a file over the serial port (base64 + md5 check) while there is no network yet |
| `jtime.sh` | sets the Jornada's clock from the PC over the serial port |
| `memtest.c` | fills N MB with a pattern and checks it (`memtest 16 2`); catches RAM mirroring |
| `scif-stub.S` | a tiny ELF that writes a line to the port: checks whether hpcboot hands over control |

The defaults are `/dev/ttyUSB0` and 115200 (`-b 19200` for the hpcboot banner and early debug kernels).

## The log of the start

Linux starts quietly, only errors get to the screen. `VERBOSE=1` in `jornada.cfg` on the card, or System Options → Kernel log in `jornada-config`, shows the whole
log, and `dmesg` prints it later. The serial port always gets it, but only once `/init` runs, about 7 seconds
after the start. To watch an earlier hang take `quiet` out of `CONFIG_CMDLINE` in `kernel/configs/`.

## If the kernel is silent

The way from hpcboot to the shell is long, and it can stop at any step. What helped:

1. **Check that the port is alive**: hpcboot prints `--------HPCBOOT--------` at 19200.
   If all you get at 115200 is `0xE0`, that is the same banner at the wrong speed.
2. **Markers written straight to the SCIF register.** hpcboot has already set up the port, so writing
   a byte to `SCFTDR` (`0xa4000156`) without any initialisation works as a beacon: one letter at the
   entry to the decompressor, at the kernel entry, in `start_kernel`, in `setup_arch` and so on. The
   problem is where the markers stop. This is how the `earlyprintk` hang was found.
3. **A minimal console of your own** built on the same register writes (`register_console` in
   `setup_arch`) gives the whole kernel log before any drivers.
4. **`earlyprintk=sh-sci.1,19200`** (with patch 0001) does the same the official way; the speed stays
   the one hpcboot has set.

## Windows CE says "exception code 40/60" right after Yes

This is a TLB miss (40 is a read, 60 a write), and it is still Windows CE that catches it: the crash
happened before the kernel installed its own handlers, or in hpcboot itself. A tiny program that only
writes a line to the SCIF (`0xa4000156`) in a loop, built as an ELF at the same address as the kernel,
tells them apart: if the line comes out of the port, hpcboot works and the kernel is to blame. This is
how it turned out that hpcboot on the 680 cannot handle a compressed kernel but can handle an
uncompressed one.

Note that a debug console writing straight to the SCIF register clears the TDFE flag and can freeze
the transmission of the regular driver (`echo > /dev/ttySC1` hangs). Normal kernels do not have it.

## Strange crashes, kernel panics in random places

Start with `memtest` at 4, 8, 12, 16 and 20 MB. This is how the RAM mirroring on the 690 was found
(see [hardware](hardware.md#memory)): a crash with an address that is a value of the test pattern.

## Hardware report

`jinfo` collects uname, cpuinfo, meminfo, iomem, interrupts, input devices, fb, platform devices,
rtc, apm, mounted file systems and dmesg in `/tmp/jinfo.txt` and copies it to the card as `JINFO.TXT`.

## Rescue shell

If `/init` does not find the card or `rootfs.img`, it prints the reason and leaves you in the
initramfs shell (BusyBox). All the hardware is visible from there, and the card can be mounted by hand:

```bash
mount -t vfat /dev/sda1 /mnt/cf
```
