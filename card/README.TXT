Linux for HP Jornada 680/690
============================

hpcboot-sh3.exe   boot loader from NetBSD/hpcsh (runs under Windows CE)
jornada690.elf    Linux kernel for the Jornada 690 (32 MB)
jornada680.elf    Linux kernel for the Jornada 680 (16 MB)
rootfs.img        Linux root file system (ext4 image, do not edit from Windows)
jornada.cfg       your settings (copy from jornada.cfg.example): IP address, host name, Wi-Fi
packages.txt      written by Linux: the programs you installed, to bring them back later
authorized_keys   your SSH public keys (one per line), for logging in over the network

Boot: run hpcboot-sh3.exe, choose this card, kernel file jornada690.elf (or jornada680.elf),
platform "HP Jornada 690" (or 680), press Boot, then Yes. Back to Windows CE: Reset.

More: see the project README.
