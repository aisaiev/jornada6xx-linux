// SPDX-License-Identifier: GPL-2.0-only
// volume [N | + | -]: the volume of everything that plays, 0..100 percent (Fn + , and Fn + . call
// "volume -" and "volume +"). Without arguments prints the current one. VOLUME=N in
// /mnt/cf/jornada.cfg sets it at boot. It is the ALSA control "Master Playback Volume".
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sound/asound.h>

int main(int argc, char **argv)
{
	struct snd_ctl_elem_value v;
	const char *a = argc > 1 ? argv[1] : "";
	char *end;
	long n;
	int fd = open("/dev/snd/controlC0", O_RDWR);

	memset(&v, 0, sizeof v);
	v.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
	strcpy((char *)v.id.name, "Master Playback Volume");
	if (fd < 0 || ioctl(fd, SNDRV_CTL_IOCTL_ELEM_READ, &v) < 0) {
		fputs("volume: this kernel has no volume control\n", stderr);
		return 1;
	}
	n = v.value.integer.value[0];
	if (!*a) {
		printf("%ld\n", n);
		return 0;
	}
	if (!strcmp(a, "+"))
		n = n < 5 ? 5 : n / 10 * 10 + 10;	// 0 5 10 20 ... 100
	else if (!strcmp(a, "-"))
		n = n > 10 ? (n - 1) / 10 * 10 : n > 5 ? 5 : 0;
	else {
		n = strtol(a, &end, 10);
		if (*end || n < 0 || n > 100 || argc > 2) {
			fputs("usage: volume [0..100 | + | -]\n", stderr);
			return 1;
		}
	}
	v.value.integer.value[0] = n > 100 ? 100 : n;
	if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v) < 0) {
		perror("volume");
		return 1;
	}
	return 0;
}
