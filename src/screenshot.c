// SPDX-License-Identifier: GPL-2.0-only
// screenshot [SECONDS] [FILE.png]: saves what is on the screen, whatever draws it: the console or a
// game in its 8-bit mode (Fn + Backspace calls it). Without a name it goes to the CF card, into
// screenshots/, named by the time. The backlight blinks when the picture is taken.
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

#define DIR_ "/mnt/cf/screenshots"
#define BACKLIGHT "/sys/class/backlight/hp680-bl/bl_power"

static char name[4096];
static FILE *out;
static int ours;	// the name is ours, and so is a half-written file

static void die(const char *what)
{
	fprintf(stderr, "screenshot: %s: %s\n", what, strerror(errno));
	if (out && ours)
		unlink(name);
	exit(1);
}

static void blink(void)
{
	char c = 0;
	int f = open(BACKLIGHT, O_RDWR);

	// not when the power button has switched the screen off
	if (f >= 0 && read(f, &c, 1) == 1 && c == '0') {
		pwrite(f, "4", 1, 0);
		usleep(80000);
		pwrite(f, "0", 1, 0);
	}
	if (f >= 0)
		close(f);
}

static void put32(unsigned char *p, unsigned long v)
{
	p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}

static void chunk(const char *type, const unsigned char *data, unsigned long n)
{
	unsigned char b[4];
	unsigned long crc = crc32(crc32(0, (const Bytef *)type, 4), n ? data : (const Bytef *)"", n);

	put32(b, n);
	fwrite(b, 4, 1, out);
	fwrite(type, 4, 1, out);
	if (n)
		fwrite(data, n, 1, out);
	put32(b, crc);
	fwrite(b, 4, 1, out);
}

static void pack(z_stream *d, unsigned char *data, unsigned int n, int flush)
{
	static unsigned char z[16384];

	d->next_in = data;
	d->avail_in = n;
	do {
		if (!d->avail_out) {
			if (d->next_out)
				chunk("IDAT", z, sizeof z);
			d->next_out = z;
			d->avail_out = sizeof z;
		}
		n = deflate(d, flush);
	} while (!d->avail_out);
	if (flush == Z_FINISH)
		chunk("IDAT", z, sizeof z - d->avail_out);
}

static void open_file(const char *file)
{
	char stamp[32];
	time_t t = time(NULL);
	int f, i;

	if (file) {
		snprintf(name, sizeof name, "%s", file);
		f = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	} else {
		ours = 1;
		if (mkdir(DIR_, 0755) && errno != EEXIST)
			die(DIR_);
		strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", localtime(&t));
		snprintf(name, sizeof name, DIR_ "/%s.png", stamp);
		// more than one in a second
		for (i = 2; (f = open(name, O_WRONLY | O_CREAT | O_EXCL, 0644)) < 0 && errno == EEXIST && i < 100; i++)
			snprintf(name, sizeof name, DIR_ "/%s_%d.png", stamp, i);
	}
	if (f < 0)
		die(name);
	out = fdopen(f, "wb");
	if (!out)
		die(name);
}

int main(int argc, char **argv)
{
	static unsigned short cmap[3][256], index[65536];	// index: colour -> place in the palette + 1
	static unsigned char pal[256 * 3];
	struct fb_cmap map = { 0, 256, cmap[0], cmap[1], cmap[2], NULL };
	struct fb_var_screeninfo v;
	unsigned char head[13] = { 0 }, *screen, *raw, *p;
	unsigned short *s;
	unsigned long line, n, i, colours = 0;
	unsigned int x, y, c;
	z_stream d = { 0 };
	char *end;
	long wait;
	int fb, a = 1;

	if (a < argc) {
		wait = strtol(argv[a], &end, 10);
		if (end != argv[a] && !*end && wait >= 0) {
			a++;
			sleep(wait);
		}
	}
	if (argc - a > 1 || (a < argc && argv[a][0] == '-')) {
		fputs("usage: screenshot [SECONDS] [FILE.png]\n", stderr);
		return 1;
	}

	fb = open("/dev/fb0", O_RDONLY);
	if (fb < 0 || ioctl(fb, FBIOGET_VSCREENINFO, &v))
		die("/dev/fb0");
	if (v.bits_per_pixel != 8 && v.bits_per_pixel != 16) {
		errno = EINVAL;
		die("/dev/fb0");
	}
	line = v.xres_virtual * v.bits_per_pixel / 8;
	n = line * v.yres;
	screen = malloc(n);
	raw = malloc(v.xres * 3 + 1);
	if (!screen || !raw)
		die("memory");
	open_file(a < argc ? argv[a] : NULL);

	if (v.bits_per_pixel == 8 && ioctl(fb, FBIOGETCMAP, &map))
		die("/dev/fb0");
	if (pread(fb, screen, n, v.yoffset * line) != (ssize_t)n)
		die("/dev/fb0");
	blink();
	nice(10);	// the program on the screen goes first

	// a palette if it is enough: a third of the work, and of the file
	if (v.bits_per_pixel == 8) {
		colours = 256;
		for (i = 0; i < 256; i++)
			for (c = 0; c < 3; c++)
				pal[i * 3 + c] = cmap[c][i] >> 8;
	} else {
		for (y = 0; y < v.yres && colours <= 256; y++) {
			s = (unsigned short *)(screen + y * line);
			for (x = 0; x < v.xres; x++) {
				if (index[s[x]])
					continue;
				if (++colours > 256)
					break;
				index[s[x]] = colours;
				p = pal + (colours - 1) * 3;
				p[0] = (s[x] >> 11) * 255 / 31;
				p[1] = (s[x] >> 5 & 63) * 255 / 63;
				p[2] = (s[x] & 31) * 255 / 31;
			}
		}
	}

	fwrite("\x89PNG\r\n\x1a\n", 8, 1, out);
	put32(head, v.xres);
	put32(head + 4, v.yres);
	head[8] = 8;
	head[9] = colours <= 256 ? 3 : 2;
	chunk("IHDR", head, 13);
	if (colours <= 256)
		chunk("PLTE", pal, colours * 3);

	// line by line and with a small window, for the 16 MB of a 680
	if (deflateInit2(&d, 1, Z_DEFLATED, 13, 7, Z_DEFAULT_STRATEGY) != Z_OK)
		die("memory");
	for (y = 0; y < v.yres; y++) {
		p = raw;
		*p++ = 0;	// no filter
		s = (unsigned short *)(screen + y * line);
		if (v.bits_per_pixel == 8) {
			memcpy(p, s, v.xres);
			p += v.xres;
		} else if (colours <= 256) {
			for (x = 0; x < v.xres; x++)
				*p++ = index[s[x]] - 1;
		} else {
			for (x = 0; x < v.xres; x++) {
				*p++ = (s[x] >> 11) * 255 / 31;
				*p++ = (s[x] >> 5 & 63) * 255 / 63;
				*p++ = (s[x] & 31) * 255 / 31;
			}
		}
		pack(&d, raw, p - raw, y + 1 == v.yres ? Z_FINISH : Z_NO_FLUSH);
	}
	chunk("IEND", NULL, 0);
	// on the card before the card is pulled out
	if (fflush(out) || ferror(out) || fsync(fileno(out)) || fclose(out))
		die(name);
	puts(name);
	return 0;
}
