// SPDX-License-Identifier: GPL-2.0-only
/*
 * tscal - calibrate the touchscreen of the HP Jornada 6xx
 *
 *   tscal                   touch four crosses; prints XMIN XMAX YMIN YMAX and uses them
 *   tscal A B C D           use these
 *   tscal -p                print what is used now
 *
 * The limits are kept by the kernel (EVIOCSABS), gpm reads them at every touch.
 */
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int ts_open(void)
{
	char name[64], path[32];
	int i, fd;

	for (i = 0; i < 16; i++) {
		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		fd = open(path, O_RDWR);
		if (fd < 0)
			continue;
		memset(name, 0, sizeof(name));
		ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
		if (!strcmp(name, "HP Jornada touchscreen"))
			return fd;
		close(fd);
	}
	return -1;
}

static int set(int fd, int axis, int min, int max)
{
	struct input_absinfo a;

	if (max - min < 200 || ioctl(fd, EVIOCGABS(axis), &a) < 0)
		return -1;
	a.minimum = min;
	a.maximum = max;
	return ioctl(fd, EVIOCSABS(axis), &a);
}

/* one touch, the middle of its samples without the first one; -1 after 30 seconds */
static int touch(int fd, int *px, int *py)
{
	struct pollfd p = { fd, POLLIN };
	struct input_event e;
	struct input_absinfo a;
	int x, y, down = 0, n = 0;
	long sx = 0, sy = 0;

	/* the kernel sends only what has changed */
	ioctl(fd, EVIOCGABS(ABS_X), &a), x = a.value;
	ioctl(fd, EVIOCGABS(ABS_Y), &a), y = a.value;
	while (poll(&p, 1, 30000) > 0 && read(fd, &e, sizeof(e)) == sizeof(e)) {
		if (e.type == EV_ABS && e.code == ABS_X)
			x = e.value;
		if (e.type == EV_ABS && e.code == ABS_Y)
			y = e.value;
		if (e.type == EV_KEY && e.code == BTN_TOUCH)
			down = e.value;
		if (e.type != EV_SYN)
			continue;
		if (down) {
			if (n++)
				sx += x, sy += y;
		} else if (n > 2) {
			*px = sx / (n - 1);
			*py = sy / (n - 1);
			return 0;
		} else {
			n = 0, sx = sy = 0;	/* too short */
		}
	}
	return -1;
}

int main(int argc, char **argv)
{
	struct winsize w = { 30, 80 };
	int col[4], row[4];	/* the crosses are in the middles of these character cells */
	int fd = ts_open(), i, x[4], y[4], l, r, t, b, lim[4];
	struct input_absinfo ax, ay;

	if (fd < 0) {
		fprintf(stderr, "tscal: no touchscreen\n");
		return 1;
	}
	if (argc == 5) {
		if (set(fd, ABS_X, atoi(argv[1]), atoi(argv[2])) || set(fd, ABS_Y, atoi(argv[3]), atoi(argv[4]))) {
			fprintf(stderr, "tscal: wrong limits\n");
			return 1;
		}
		return 0;
	}
	if (argc == 2) {
		ioctl(fd, EVIOCGABS(ABS_X), &ax);
		ioctl(fd, EVIOCGABS(ABS_Y), &ay);
		printf("%d %d %d %d\n", ax.minimum, ax.maximum, ay.minimum, ay.maximum);
		return 0;
	}
	if (ioctl(2, TIOCGWINSZ, &w) < 0 || w.ws_col < 40 || w.ws_row < 20)
		w.ws_col = 80, w.ws_row = 30;
	col[0] = col[3] = 4, col[1] = col[2] = w.ws_col - 3;
	row[0] = row[1] = 3, row[2] = row[3] = w.ws_row - 2;
	ioctl(fd, EVIOCGRAB, 1);	/* not for gpm now */
	for (i = 0; i < 4; i++) {
		fprintf(stderr, "\033[0m\033[2J\033[%d;%dHTouch the middle of the cross (%d of 4)", w.ws_row / 2, w.ws_col / 2 - 19, i + 1);
		fprintf(stderr, "\033[%d;%dH|\033[%d;%dH-+-\033[%d;%dH|\033[?25l", row[i] - 1, col[i], row[i], col[i] - 1, row[i] + 1, col[i]);
		if (touch(fd, &x[i], &y[i])) {
			fprintf(stderr, "\033[?25h\033[2J\033[Htscal: no touch, nothing is changed\n");
			return 1;
		}
		usleep(300000);
	}
	fprintf(stderr, "\033[?25h\033[2J\033[H");
	l = (x[0] + x[3]) / 2, r = (x[1] + x[2]) / 2, t = (y[0] + y[1]) / 2, b = (y[2] + y[3]) / 2;
	fprintf(stderr, "touched: %d,%d  %d,%d  %d,%d  %d,%d\n", x[0], y[0], x[1], y[1], x[2], y[2], x[3], y[3]);
	if (abs(x[0] - x[3]) > 60 || abs(x[1] - x[2]) > 60 || abs(y[0] - y[1]) > 80 || abs(y[2] - y[3]) > 80) {
		fprintf(stderr, "tscal: the touches do not fit together, nothing is changed\n");
		return 1;
	}
	lim[0] = l - (r - l) * (2 * col[0] - 1) / (2 * (col[1] - col[0]));
	lim[1] = r + (r - l) * (2 * w.ws_col + 1 - 2 * col[1]) / (2 * (col[1] - col[0]));
	lim[2] = t - (b - t) * (2 * row[0] - 1) / (2 * (row[2] - row[0]));
	lim[3] = b + (b - t) * (2 * w.ws_row + 1 - 2 * row[2]) / (2 * (row[2] - row[0]));
	if (set(fd, ABS_X, lim[0], lim[1]) || set(fd, ABS_Y, lim[2], lim[3])) {
		fprintf(stderr, "tscal: wrong limits, nothing is changed\n");
		return 1;
	}
	printf("%d %d %d %d\n", lim[0], lim[1], lim[2], lim[3]);
	return 0;
}
