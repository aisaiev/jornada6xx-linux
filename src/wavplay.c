/*
 * wavplay - play a WAV file (or raw unsigned 8-bit mono) on the OSS /dev/dsp.
 * The Jornada 6xx DAC takes unsigned 8-bit mono only, so 16-bit samples are
 * reduced to 8 bits and stereo is mixed down to mono here.
 *
 *   wavplay file.wav
 *   wavplay -r 22050 file.raw      raw unsigned 8-bit mono at the given rate
 */
#include <fcntl.h>
#include <linux/soundcard.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }

int main(int argc, char **argv)
{
	int rate = 8000, chans = 1, bits = 8, raw = 0, opt;
	while ((opt = getopt(argc, argv, "r:")) != -1)
		if (opt == 'r') { rate = atoi(optarg); raw = 1; }
	if (optind >= argc) {
		fprintf(stderr, "usage: wavplay [-r rate] file\n");
		return 2;
	}
	FILE *f = fopen(argv[optind], "rb");
	if (!f) { perror(argv[optind]); return 1; }

	if (!raw) {
		uint8_t h[12], ch[8];
		if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) {
			fprintf(stderr, "not a WAV file (use -r RATE for raw u8 mono)\n");
			return 1;
		}
		for (;;) {	/* walk the chunks up to "data" */
			if (fread(ch, 1, 8, f) != 8) { fprintf(stderr, "no data chunk\n"); return 1; }
			uint32_t len = le32(ch + 4);
			if (!memcmp(ch, "fmt ", 4)) {
				uint8_t fmt[16];
				if (len < 16 || fread(fmt, 1, 16, f) != 16) return 1;
				if (le16(fmt) != 1) { fprintf(stderr, "only PCM WAV is supported\n"); return 1; }
				chans = le16(fmt + 2);
				rate = le32(fmt + 4);
				bits = le16(fmt + 14);
				fseek(f, len - 16 + (len & 1), SEEK_CUR);
			} else if (!memcmp(ch, "data", 4)) {
				break;
			} else {
				fseek(f, len + (len & 1), SEEK_CUR);
			}
		}
		if ((bits != 8 && bits != 16) || chans < 1 || chans > 2) {
			fprintf(stderr, "unsupported: %d-bit, %d channels\n", bits, chans);
			return 1;
		}
	}

	int dsp = open("/dev/dsp", O_WRONLY);
	if (dsp < 0) { perror("/dev/dsp"); return 1; }
	int v = AFMT_U8;
	ioctl(dsp, SNDCTL_DSP_SETFMT, &v);
	v = 1;
	ioctl(dsp, SNDCTL_DSP_CHANNELS, &v);
	v = rate;
	if (ioctl(dsp, SNDCTL_DSP_SPEED, &v) < 0) { perror("SNDCTL_DSP_SPEED"); return 1; }
	if (v != rate)
		fprintf(stderr, "wavplay: %d Hz is not supported, playing at %d Hz\n", rate, v);

	/*
	 * Convert the whole file to u8 mono in memory before playing: reading the
	 * CF card while playing adds interrupt latency, which is audible.
	 */
	int frame = chans * bits / 8;
	size_t cap = 1 << 16, len = 0, n;
	uint8_t in[4096], *pcm = malloc(cap);
	if (!pcm) { perror("malloc"); return 1; }
	while ((n = fread(in, 1, sizeof(in) / frame * frame, f)) > 0) {
		size_t frames = n / frame, i;
		if (len + frames > cap) {
			cap *= 2;
			if (!(pcm = realloc(pcm, cap))) { perror("realloc"); return 1; }
		}
		for (i = 0; i < frames; i++) {
			int s = 0, c;
			for (c = 0; c < chans; c++)
				s += bits == 8 ? in[i * frame + c] - 128
					       : (int16_t)le16(in + i * frame + c * 2) >> 8;
			pcm[len++] = (uint8_t)(s / chans + 128);
		}
	}
	for (size_t off = 0; off < len; ) {
		ssize_t w = write(dsp, pcm + off, len - off);
		if (w < 0) { perror("write"); return 1; }
		off += w;
	}
	ioctl(dsp, SNDCTL_DSP_SYNC, 0);
	close(dsp);
	return 0;
}
