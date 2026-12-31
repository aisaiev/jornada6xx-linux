// SPDX-License-Identifier: GPL-2.0-only
/*
 * radio - internet radio for the HP Jornada 6xx: MP3 over http and https, played
 * on the OSS /dev/dsp as unsigned 8-bit mono. The screen follows cliamp
 * (https://github.com/bjarneo/cliamp), the stations come from the Radio Browser
 * directory (https://www.radio-browser.info).
 *
 *   radio                 the player; my stations are in /mnt/cf/radio.txt
 *   radio http://...      the player, starting with this station
 *   radio -n http://...   no screen, just play (-t SECONDS to stop)
 *
 * 32 kHz and faster streams are decoded at half rate, and stereo is mixed down
 * before the synthesis: together that halves the work of the decoder, and the
 * 8-bit DAC and the small speaker would not show the difference.
 */
#define _GNU_SOURCE
#define NCURSES_WIDECHAR 1
#include <bearssl.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/kd.h>
#include <linux/soundcard.h>
#include <limits.h>
#include <locale.h>
#include <mad.h>
#include <ncurses.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

#ifndef DSP
#define DSP		"/dev/dsp"
#endif
#define NETBUF		(128 * 1024)	/* 8 s at 128 kbit/s */
#define PREBUF		(32 * 1024)
#define BASS_CUT	250		/* Hz */
#define BANDS		10
#define VIS_ROWS	4
#define RETRY		5		/* seconds between attempts */

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/* ---- text: the console font has no Cyrillic, so transliterate there ---- */

static int translit;

static const char *cyr(unsigned c)
{
	static const char *const low[] = {	/* U+0430 .. U+045F */
		"a","b","v","h","d","e","zh","z","y","i","k","l","m","n","o","p",
		"r","s","t","u","f","kh","ts","ch","sh","shch","","y","","e","iu","ia",
		"e","io","d","g","ie","z","i","i","j","l","n","c","k","i","u","dz" };
	static char up[6];
	unsigned l = c >= 0x430 ? c : c >= 0x410 ? c + 0x20 : c + 0x50;
	const char *s;
	if (c == 0x490 || c == 0x491) return c == 0x490 ? "G" : "g";
	if (c < 0x400 || c > 0x45f) return NULL;
	s = low[l - 0x430];
	if (c >= 0x430 || !*s) return s;
	snprintf(up, sizeof up, "%c%s", *s - 32, s + 1);
	return up;
}

/* Copy a name or title for the screen: fix the encoding, drop control characters. */
static void text(char *out, size_t size, const char *in)
{
	const uint8_t *p = (const uint8_t *)in;
	size_t n = 0;
	int utf8 = 1, i, len;

	for (const uint8_t *q = p; *q && utf8; q += len) {
		len = *q < 0x80 ? 1 : (*q & 0xe0) == 0xc0 ? 2 : (*q & 0xf0) == 0xe0 ? 3 : (*q & 0xf8) == 0xf0 ? 4 : 0;
		if (!len) utf8 = 0;
		for (i = 1; i < len && utf8; i++) if ((q[i] & 0xc0) != 0x80) utf8 = 0;
	}
	while (*p && n + 5 < size) {
		unsigned c = *p;
		const char *s = NULL;
		if (c < 0x80) len = 1;
		else if (utf8) {
			len = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : 2;
			c &= 0xff >> (len + 1);
			for (i = 1; i < len; i++) c = c << 6 | (p[i] & 0x3f);
		} else {		/* old stations: Windows-1251 */
			static const uint16_t w[][2] = { {0xa8,0x401},{0xaa,0x404},{0xaf,0x407},{0xa5,0x490},{0xb2,0x406},{0xb3,0x456},{0xb4,0x491},{0xb8,0x451},{0xba,0x454},{0xbf,0x457},
				{0x91,'\''},{0x92,'\''},{0x93,'"'},{0x94,'"'},{0x84,'"'},{0xab,'"'},{0xbb,'"'},{0x96,'-'},{0x97,'-'},{0xa0,' '},{0xb9,'#'} };
			len = 1;
			if (c >= 0xc0) c += 0x410 - 0xc0;
			else { unsigned b = c; c = '?'; for (i = 0; i < (int)(sizeof w / sizeof *w); i++) if (w[i][0] == b) c = w[i][1]; }
		}
		p += len;
		if (c < 0x20 || c == 0x7f) c = ' ';
		if (c == 0x2018 || c == 0x2019 || c == 0x2bc) c = '\'';
		if (c == 0x201c || c == 0x201d || c == 0xab || c == 0xbb || c == 0x201e) c = '"';
		if (c == 0x2013 || c == 0x2014) c = '-';
		if (translit && c >= 0x400) { s = cyr(c); if (!s) s = "?"; }
		if (s) { while (*s && n + 1 < size) out[n++] = *s++; }
		else if (c < 0x80) out[n++] = c;
		else if (c < 0x800) { out[n++] = 0xc0 | c >> 6; out[n++] = 0x80 | (c & 0x3f); }
		else if (c < 0x10000) { out[n++] = 0xe0 | c >> 12; out[n++] = 0x80 | (c >> 6 & 0x3f); out[n++] = 0x80 | (c & 0x3f); }
		else out[n++] = '?';
	}
	out[n] = 0;
}

/* ---- lists: my stations and the Radio Browser catalogue ---- */

enum { L_ROOT, L_STATIONS, L_COUNTRIES, L_TAGS };
enum { R_STATION, R_MINE, R_HEAD, R_HOME, R_COUNTRIES, R_TAGS };	/* what a row is */
#define PAGE	100
#define API	"http://de1.api.radio-browser.info/csv/"
/* only what this player can play */
#define PLAYABLE "codec=MP3&hidebroken=true"

struct station { char name[80], url[256], info[40]; int id, rate; };
static struct view {
	int kind, n, sel, top, more, asked;
	int mine;			/* a playlist of my stations */
	char title[80], query[400];
	struct station *st;
} views[6];
static struct view last;		/* the playlist left with Esc; Esc goes back to it */
static int depth;			/* the list on the screen is views[depth] */
static struct station curst;		/* what plays */
static char minefile[128] = "/mnt/cf/radio.txt", homecc[4], homename[80], note[128];
static double t_note;
#define V	(&views[depth])

static void notify(const char *f, ...)
{
	va_list a;
	va_start(a, f);
	vsnprintf(note, sizeof note, f, a);
	va_end(a);
	t_note = now();
}

static struct station *add_row(struct view *v, const char *name, const char *url, const char *info)
{
	struct station *s = v->st;
	if (!(v->n % 64) && !(s = realloc(v->st, (v->n + 64) * sizeof *s))) return NULL;
	v->st = s;
	s += v->n++;
	memset(s, 0, sizeof *s);
	text(s->name, sizeof s->name, name);
	snprintf(s->url, sizeof s->url, "%s", url);
	snprintf(s->info, sizeof s->info, "%s", info);
	return s;
}

static char *trim(char *s)
{
	char *e;
	while (*s == ' ' || *s == '\t') s++;
	for (e = s + strlen(s); e > s && strchr(" \t\r\n", e[-1]); ) *--e = 0;
	return s;
}

/* "name | address" or just an address; returns 0 for comments and blank lines */
static int parse_line(char *s, char **name, char **url)
{
	char *p;
	if (!strncmp(s, "\xef\xbb\xbf", 3)) s += 3;	/* Notepad's BOM */
	s = trim(s);
	if (!*s || *s == '#') return 0;
	*name = *url = s;
	if ((p = strrchr(s, '|'))) { *p = 0; *name = trim(s); *url = trim(p + 1); }
	return 1;
}

static int load_stations(struct view *v, const char *file)
{
	char l[512], *name, *url;
	struct station *s;
	FILE *f = fopen(file, "r");
	if (!f) return 0;
	while (fgets(l, sizeof l, f)) if (parse_line(l, &name, &url) && (s = add_row(v, name, url, ""))) s->id = R_MINE;
	fclose(f);
	return v->n;
}

static int lists_stations(const struct view *v) { return v->kind == L_ROOT || v->kind == L_STATIONS; }
static int is_station(const struct station *s) { return s->id == R_STATION || s->id == R_MINE; }

static int find_row(struct view *v, const char *url, int id)	/* id < 0: any */
{
	for (int i = 0; i < v->n; i++)
		if (is_station(&v->st[i]) && (id < 0 || v->st[i].id == id) && !strcmp(v->st[i].url, url)) return i;
	return -1;
}

static void view_clear(struct view *v) { free(v->st); v->st = NULL; v->n = v->sel = v->top = v->more = v->asked = 0; }

static struct view *push(int kind, const char *title)
{
	if (depth < (int)(sizeof views / sizeof *views) - 1) depth++;
	view_clear(V);
	V->kind = kind;
	V->mine = 0;
	V->query[0] = 0;
	snprintf(V->title, sizeof V->title, "%s", title);
	return V;
}

static void add_special(struct view *v, int id, const char *name)
{
	struct station *s = add_row(v, name, "", "");
	if (s) s->id = id;
}

static int load_rows(struct view *v) { int n = v->n; load_stations(v, minefile); return v->n - n; }

/* The first screen: places, my stations, and the catalogue of popular ones. */
static void root_build(void)
{
	struct view *v = &views[0], old = *v;
	struct station was = { 0 }, *s;
	int i;

	if (old.n) was = old.st[old.sel];
	memset(v, 0, sizeof *v);
	v->kind = L_ROOT;
	strcpy(v->title, "Radio");
	v->more = old.more;
	v->asked = old.asked;
	add_special(v, R_HEAD, "My stations");
	if (!load_rows(v)) v->n--;			/* no heading over nothing */
	else add_special(v, R_HEAD, "");
	add_special(v, R_HEAD, "Countries & genres");
	if (homecc[0]) add_special(v, R_HOME, homename);
	add_special(v, R_COUNTRIES, "Browse all countries");
	add_special(v, R_TAGS, "Browse genres & tags");
	add_special(v, R_HEAD, "");
	add_special(v, R_HEAD, "Catalog");
	for (i = 0; i < old.n; i++)
		if (old.st[i].id == R_STATION && (s = add_row(v, "", "", ""))) *s = old.st[i];
	free(old.st);
	for (i = 0, v->sel = -1; i < v->n && v->sel < 0; i++)
		if (v->st[i].id == was.id && was.name[0] && !strcmp(v->st[i].name, was.name) && !strcmp(v->st[i].url, was.url)) v->sel = i;
	if (v->sel < 0) v->sel = was.name[0] && old.sel < v->n ? old.sel : 1;
	while (v->st[v->sel].id == R_HEAD && v->sel > 0) v->sel--;
	while (v->st[v->sel].id == R_HEAD) v->sel++;
	v->top = old.top;
}

static int is_mine(const char *url) { return find_row(&views[0], url, R_MINE) >= 0; }

#define HEADER \
	"# My stations, one per line:\r\n" \
	"#   name | address\r\n" \
	"# The address is http:// or https:// and the station must be MP3 (no AAC).\r\n" \
	"# Lines that begin with # are skipped. Example:\r\n" \
	"#   Classic FM | http://media-ice.musicradio.com/ClassicFMMP3\r\n"

static void mine_reload(struct view *v)
{
	int sel = v->sel, top = v->top;
	if (!v->mine) return;
	view_clear(v);
	load_stations(v, minefile);
	v->sel = sel < v->n ? sel : v->n ? v->n - 1 : 0;
	v->top = top;
}

/* Add the station to my list, or take it out of there. */
static void favorite(const struct station *s)
{
	char l[512], copy[512], tmp[140], *name, *url;
	int found = 0, end_char = '\n', c;
	FILE *f = fopen(minefile, "r"), *o;

	snprintf(tmp, sizeof tmp, "%s.new", minefile);
	if (!(o = fopen(tmp, "w"))) { notify("cannot write %s", tmp); if (f) fclose(f); return; }
	if (!f) fputs(HEADER, o);
	while (f && fgets(l, sizeof l, f)) {
		strcpy(copy, l);
		if (parse_line(copy, &name, &url) && !strcmp(url, s->url)) { found = 1; continue; }
		fputs(l, o);
		end_char = l[0] ? l[strlen(l) - 1] : end_char;
	}
	if (f) fclose(f);
	if (!found) {
		if (end_char != '\n') fputc('\n', o);
		for (const char *p = s->name; (c = *p); p++) fputc(c == '|' ? '/' : c, o);
		fprintf(o, " | %s\n", s->url);
	}
	if (fflush(o) || ferror(o) || fsync(fileno(o)) || fclose(o) || rename(tmp, minefile)) { unlink(tmp); notify("cannot write %s", minefile); return; }
	notify(found ? "Removed from my stations: %s" : "Added to my stations: %s", s->name);
	root_build();
	for (int i = 1; i <= depth; i++) mine_reload(&views[i]);
	mine_reload(&last);
}

/* ---- sockets, with TLS (BearSSL) for https ---- */

/*
 * The certificate of the station is not checked: that would need a list of
 * authorities and a right clock, and https here only means that a station can
 * be heard at all. Nothing secret is sent. Treat it like plain http.
 */
struct tls {
	br_ssl_client_context cc;
	br_x509_minimal_context unused;
	const br_x509_class *x509;		/* our "engine" begins here */
	br_x509_decoder_context dec;
	int certs;
	unsigned char io[BR_SSL_BUFSIZE_BIDI];
};
#define TLS_OF(c) ((struct tls *)((char *)(c) - offsetof(struct tls, x509)))
static struct tls *tls_of[64];			/* by file descriptor */

static void x_start(const br_x509_class **c, const char *name) { (void)name; TLS_OF(c)->certs = 0; }
static void x_cert(const br_x509_class **c, uint32_t len) { (void)len; if (!TLS_OF(c)->certs) br_x509_decoder_init(&TLS_OF(c)->dec, NULL, NULL); }
static void x_append(const br_x509_class **c, const unsigned char *b, size_t n) { if (!TLS_OF(c)->certs) br_x509_decoder_push(&TLS_OF(c)->dec, b, n); }
static void x_cert_end(const br_x509_class **c) { TLS_OF(c)->certs++; }
static unsigned x_end(const br_x509_class **c) { return br_x509_decoder_get_pkey(&TLS_OF(c)->dec) ? 0 : BR_ERR_X509_BAD_DN; }
static const br_x509_pkey *x_pkey(const br_x509_class *const *c, unsigned *usages)
{
	if (usages) *usages = BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN;
	return br_x509_decoder_get_pkey(&TLS_OF(c)->dec);
}
static const br_x509_class x_any = { sizeof(br_x509_class *), x_start, x_cert, x_append, x_cert_end, x_end, x_pkey };

/* Pass records between the engine and the socket. 1: progress, 0: would block, -1: over */
static int tls_pump(int s, struct tls *t, int want)	/* want: a state to stop at */
{
	br_ssl_engine_context *e = &t->cc.eng;
	int moved = 0;
	for (;;) {
		unsigned st = br_ssl_engine_current_state(e);
		unsigned char *b;
		size_t n;
		ssize_t r;
		if (st & BR_SSL_CLOSED) return -1;
		if (st & want) return 1;
		if (st & BR_SSL_SENDREC) {
			b = br_ssl_engine_sendrec_buf(e, &n);
			r = write(s, b, n);
			if (r > 0) { br_ssl_engine_sendrec_ack(e, r); moved = 1; continue; }
			if (errno != EAGAIN && errno != EINTR) return -1;
			return moved;
		}
		if (!(st & BR_SSL_RECVREC)) return moved;
		b = br_ssl_engine_recvrec_buf(e, &n);
		r = read(s, b, n);
		if (r > 0) { br_ssl_engine_recvrec_ack(e, r); moved = 1; continue; }
		if (!r || (errno != EAGAIN && errno != EINTR)) return -1;
		return moved;
	}
}

static ssize_t sread(int s, void *p, size_t n)		/* like read(), never waits */
{
	struct tls *t = tls_of[s];
	unsigned char *b;
	size_t k;
	if (!t) return read(s, p, n);
	if (!(br_ssl_engine_current_state(&t->cc.eng) & BR_SSL_RECVAPP) && tls_pump(s, t, BR_SSL_RECVAPP) < 0) return 0;
	if (!(b = br_ssl_engine_recvapp_buf(&t->cc.eng, &k))) { errno = EAGAIN; return -1; }
	if (k > n) k = n;
	memcpy(p, b, k);
	br_ssl_engine_recvapp_ack(&t->cc.eng, k);
	return k;
}

static int swait(int s, int out)
{
	struct pollfd p = { s, out ? POLLOUT : POLLIN, 0 };
	return poll(&p, 1, 10000) > 0;
}

static int swrite(int s, const char *p, size_t n)	/* a short request; 0: sent */
{
	struct tls *t = tls_of[s];
	unsigned char *b;
	size_t k;
	if (!t) return write(s, p, n) == (ssize_t)n ? 0 : -1;
	for (;;) {					/* the first call goes through the handshake */
		int r = tls_pump(s, t, BR_SSL_SENDAPP);
		if (r < 0) return -1;
		if ((b = br_ssl_engine_sendapp_buf(&t->cc.eng, &k))) break;
		if (!swait(s, br_ssl_engine_current_state(&t->cc.eng) & BR_SSL_SENDREC)) return -1;
	}
	if (k < n) return -1;
	memcpy(b, p, n);
	br_ssl_engine_sendapp_ack(&t->cc.eng, n);
	br_ssl_engine_flush(&t->cc.eng, 0);
	while (br_ssl_engine_current_state(&t->cc.eng) & BR_SSL_SENDREC)
		if (tls_pump(s, t, BR_SSL_RECVAPP | BR_SSL_SENDAPP) < 0 || !swait(s, 1)) return -1;
	return 0;
}

static void sclose(int s)
{
	free(tls_of[s]);
	tls_of[s] = NULL;
	close(s);
}

static int tls_start(int s, const char *host)
{
	struct tls *t = s < 64 ? calloc(1, sizeof *t) : NULL;
	if (!t) return -1;
	br_ssl_client_init_full(&t->cc, &t->unused, NULL, 0);
	t->x509 = &x_any;
	br_ssl_engine_set_x509(&t->cc.eng, &t->x509);
	br_ssl_engine_set_buffer(&t->cc.eng, t->io, sizeof t->io, 1);
	if (!br_ssl_client_reset(&t->cc, host, 0)) { free(t); return -1; }
	tls_of[s] = t;
	return 0;
}

/* ---- connecting, in a thread: name lookups and connect() may take long ---- */

struct conn {
	char url[512], name[128], err[96];
	int fd, metaint, brate, hopeless;	/* hopeless: no use in trying again */
	char *body;		/* for a document instead of a stream */
	size_t len;
	int document;
	volatile int done, abandoned;
};
static pthread_mutex_t conn_lock = PTHREAD_MUTEX_INITIALIZER;

static int rdline(int s, char *l, size_t n)
{
	size_t i = 0;
	char c;
	for (;;) {
		ssize_t r = sread(s, &c, 1);
		if (r < 0 && (errno == EAGAIN || errno == EINTR)) { if (!swait(s, 0)) return -1; continue; }
		if (r != 1) return -1;
		if (c == '\n') break;
		if (c != '\r' && i + 1 < n) l[i++] = c;
	}
	l[i] = 0;
	return i;
}

static int dial(struct conn *c, const char *host, const char *port)
{
	struct addrinfo hint = { .ai_socktype = SOCK_STREAM, .ai_family = AF_INET }, *ai, *a;
	struct timeval tv = { 10, 0 };
	int s = -1;
	if (getaddrinfo(host, port, &hint, &ai)) { snprintf(c->err, sizeof c->err, "cannot find %.60s", host); return -1; }
	for (a = ai; a; a = a->ai_next) {
		if ((s = socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC, 0)) < 0) continue;
		setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
		if (!connect(s, a->ai_addr, a->ai_addrlen)) break;
		close(s);
		s = -1;
	}
	freeaddrinfo(ai);
	if (s >= 0) fcntl(s, F_SETFL, O_NONBLOCK);
	if (s < 0) snprintf(c->err, sizeof c->err, "cannot connect to %.60s", host);
	return s;
}

static int http_open(struct conn *c)
{
	char host[200], port[8], req[1024], l[1024], loc[512], *p, *path, *at;
	for (int hop = 0; hop < 6; hop++) {
		int s, n, code, list = 0, tls = !strncasecmp(c->url, "https://", 8);
		size_t hl;
		if (!tls && strncasecmp(c->url, "http://", 7)) { c->hopeless = 1; snprintf(c->err, sizeof c->err, "not an address: %.60s", c->url); return -1; }
		at = c->url + (tls ? 8 : 7);
		path = strchr(at, '/');
		hl = path ? (size_t)(path - at) : strlen(at);
		if (hl >= sizeof host) return -1;
		memcpy(host, at, hl);
		host[hl] = 0;
		strcpy(port, tls ? "443" : "80");
		n = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: jornada-radio/1.0\r\nIcy-MetaData: 1\r\nConnection: close\r\n\r\n", path ? path : "/", host);
		if ((p = strrchr(host, ':'))) { *p = 0; snprintf(port, sizeof port, "%s", p + 1); }
		if ((s = dial(c, host, port)) < 0) return -1;
		if (tls && tls_start(s, host)) { close(s); return -1; }
		if (n >= (int)sizeof req || swrite(s, req, n)) {
			if (tls) snprintf(c->err, sizeof c->err, "https failed at %.50s (%d)", host, tls_of[s] ? br_ssl_engine_last_error(&tls_of[s]->cc.eng) : 0);
			else snprintf(c->err, sizeof c->err, "no answer from %.60s", host);
			sclose(s);
			return -1;
		}
		if (rdline(s, l, sizeof l) <= 0) {
			snprintf(c->err, sizeof c->err, "no answer from %.60s", host);
			sclose(s);
			return -1;
		}
		p = strchr(l, ' ');
		code = p ? atoi(p) : 0;
		loc[0] = 0;
		c->metaint = c->brate = 0;
		while ((n = rdline(s, l, sizeof l)) > 0) {
			if (!(p = strchr(l, ':'))) continue;
			*p++ = 0;
			p = trim(p);
			if (!strcasecmp(l, "location")) snprintf(loc, sizeof loc, "%s", p);
			else if (!strcasecmp(l, "icy-metaint")) c->metaint = atoi(p);
			else if (!strcasecmp(l, "icy-br")) c->brate = atoi(p);
			else if (!strcasecmp(l, "icy-name")) snprintf(c->name, sizeof c->name, "%s", p);
			else if (!strcasecmp(l, "content-type")) {
				if (strcasestr(p, "mpegurl") || strcasestr(p, "scpls")) list = 1;
				else if (strcasestr(p, "aac") || strcasestr(p, "ogg")) { c->hopeless = 1; snprintf(c->err, sizeof c->err, "not an MP3 station (%.40s)", p); sclose(s); return -1; }
			}
		}
		if (n < 0) { snprintf(c->err, sizeof c->err, "no answer from %.60s", host); sclose(s); return -1; }
		if (code == 200 && list)		/* a playlist: take its first address */
			while (rdline(s, l, sizeof l) >= 0 && !loc[0])
				if ((p = strcasestr(l, "http"))) snprintf(loc, sizeof loc, "%s", trim(p));
		if (loc[0] && (list || (code >= 300 && code < 400))) {
			sclose(s);
			if (loc[0] == '/') { snprintf(req, sizeof req, "%.*s%s", (int)(at - c->url + strlen(host) + (port[0] && strcmp(port, tls ? "443" : "80") ? strlen(port) + 1 : 0)), c->url, loc); snprintf(loc, sizeof loc, "%.511s", req); }
			snprintf(c->url, sizeof c->url, "%s", loc);
			continue;
		}
		if (code != 200) { snprintf(c->err, sizeof c->err, "the station answered: HTTP %d", code); sclose(s); return -1; }
		return s;
	}
	snprintf(c->err, sizeof c->err, "too many redirects");
	return -1;
}

static int http_body(struct conn *c);

static void conn_free(struct conn *c)
{
	if (c->fd >= 0 && !c->document) sclose(c->fd);
	free(c->body);
	free(c);
}

static void *conn_thread(void *arg)
{
	struct conn *c = arg;
	int drop;
	c->fd = c->document ? http_body(c) : http_open(c);
	pthread_mutex_lock(&conn_lock);
	c->done = 1;
	drop = c->abandoned;
	pthread_mutex_unlock(&conn_lock);
	if (drop) conn_free(c);
	return NULL;
}

static struct conn *conn_start(const char *url, int document)
{
	struct conn *c = calloc(1, sizeof *c);
	pthread_attr_t a;
	pthread_t t;
	if (!c) return NULL;
	snprintf(c->url, sizeof c->url, "%s", url);
	c->document = document;
	pthread_attr_init(&a);
	pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&a, 128 * 1024);
	if (pthread_create(&t, &a, conn_thread, c)) { free(c); c = NULL; }
	pthread_attr_destroy(&a);
	return c;
}

static void conn_drop(struct conn *c)
{
	int done;
	if (!c) return;
	pthread_mutex_lock(&conn_lock);
	done = c->done;
	c->abandoned = 1;
	pthread_mutex_unlock(&conn_lock);
	if (done) conn_free(c);
}

/* ---- the catalogue, fetched in a thread ---- */

#define MAXBODY	(512 * 1024)
static struct conn *asking;		/* the request for the list on the screen */

static int http_body(struct conn *c)	/* a whole document into c->body */
{
	int s, n;
	size_t room = 0;
	if ((s = http_open(c)) < 0) return -1;
	for (;;) {
		if (room - c->len < 4096) {
			char *b = room < MAXBODY ? realloc(c->body, (room += 65536)) : NULL;
			if (!b) break;
			c->body = b;
		}
		if (c->abandoned) break;
		n = sread(s, c->body + c->len, room - c->len - 1);
		if (n < 0 && (errno == EAGAIN || errno == EINTR)) { if (!swait(s, 0)) break; continue; }
		if (n <= 0) { sclose(s); c->body[c->len] = 0; return 0; }
		c->len += n;
	}
	sclose(s);
	snprintf(c->err, sizeof c->err, "the catalogue did not finish its answer");
	return -1;
}

/* Split one CSV record in place; returns the number of fields. */
static int csv(char **pos, char **f, int max)
{
	char *p = *pos, *o;
	int n = 0;
	if (!*p) return 0;
	for (;;) {
		char end;
		if (n < max) f[n] = p;
		n++;
		o = p;
		if (*p == '"') {
			for (p++; *p && (*p != '"' || p[1] == '"'); p++) { if (*p == '"') p++; *o++ = *p; }
			if (*p) p++;
		}
		while (*p && *p != ',' && *p != '\n') *o++ = *p++;
		end = *p;
		if (end) p++;
		if (o > *pos && o[-1] == '\r') o[-1] = 0;
		*o = 0;
		if (end != ',') break;
	}
	*pos = p;
	return n < max ? n : max;
}

static int readable(const char *s);

static void parse_list(struct view *v, char *p)
{
	struct station *row;
	char *f[64], info[40];
	int n = csv(&p, f, 64), name = -1, url = -1, rate = -1, cc = -1, count = -1, hls = -1, country = -1, rows = 0;
	for (int i = 0; i < n; i++) {
		if (!strcmp(f[i], "name")) name = i;
		else if (!strcmp(f[i], "url_resolved")) url = i;
		else if (!strcmp(f[i], "bitrate")) rate = i;
		else if (!strcmp(f[i], "countrycode") || !strcmp(f[i], "iso_3166_1")) cc = i;
		else if (!strcmp(f[i], "stationcount")) count = i;
		else if (!strcmp(f[i], "hls")) hls = i;
		else if (!strcmp(f[i], "country")) country = i;
	}
	while ((n = csv(&p, f, 64))) {
		rows++;
		if (name < 0 || name >= n || !*trim(f[name])) continue;
		if (lists_stations(v)) {
			if (url < 0 || url >= n || (strncasecmp(f[url], "http://", 7) && strncasecmp(f[url], "https://", 8)) || strlen(f[url]) > 255) continue;
			if (hls >= 0 && hls < n && f[hls][0] == '1') continue;
			if (find_row(v, f[url], R_STATION) >= 0) continue;
			if (!readable(trim(f[name]))) continue;
			info[0] = 0;
			if (country >= 0 && country < n) snprintf(info, sizeof info, "%s", f[country] + (strncmp(f[country], "The ", 4) ? 0 : 4));
			if (!strncmp(info, "United States", 13)) strcpy(info, "USA");
			if (!strncmp(info, "United Kingdom", 14)) strcpy(info, "United Kingdom");
			if ((row = add_row(v, trim(f[name]), f[url], info)) && rate >= 0 && rate < n) row->rate = atoi(f[rate]);
		} else {
			snprintf(info, sizeof info, "%.8s", count >= 0 && count < n ? f[count] : "");
			add_row(v, trim(f[name]), v->kind == L_COUNTRIES && cc >= 0 && cc < n ? f[cc] : trim(f[name]), info);
		}
	}
	v->more = lists_stations(v) && rows == PAGE ? v->more + PAGE : 0;
}

static void ask(void)			/* the list on the screen wants (more) rows */
{
	char u[640];
	conn_drop(asking);
	if (lists_stations(V))
		snprintf(u, sizeof u, API "stations/search?" PLAYABLE "&order=votes&reverse=true&limit=%d&offset=%d%s", PAGE, V->more, V->query);
	else snprintf(u, sizeof u, API "%s", V->kind == L_COUNTRIES ? "countries?hidebroken=true&order=name" : "tags?hidebroken=true&order=stationcount&reverse=true&limit=200");
	V->asked = 1;
	asking = conn_start(u, 1);
	notify("Loading...");
}

static void answered(void)
{
	if (asking->fd < 0) notify("%s", asking->err[0] ? asking->err : "the catalogue does not answer");
	else {
		int first = !V->n, i;
		parse_list(V, asking->body);
		if (first && V->kind == L_STATIONS && (i = find_row(V, curst.url, -1)) > 0) V->sel = i;
		if (V->n) note[0] = 0; else notify("Nothing found");
	}
	free(asking->body);
	free(asking);
	asking = NULL;
}

static void urlencode(char *o, size_t size, const char *s)
{
	size_t n = 0;
	for (; *s && n + 4 < size; s++) {
		if ((*s | 32) >= 'a' && (*s | 32) <= 'z') o[n++] = *s;
		else if (*s >= '0' && *s <= '9') o[n++] = *s;
		else n += sprintf(o + n, "%%%02X", (uint8_t)*s);
	}
	o[n] = 0;
}

static void browse(const char *title, const char *param, const char *value)
{
	char e[200];
	struct view *v = push(L_STATIONS, title);
	urlencode(e, sizeof e, value);
	if (*param) snprintf(v->query, sizeof v->query, "&%s=%s", param, e);
	ask();
}

static void back(void)
{
	if (!depth && !last.n) return;
	conn_drop(asking);
	asking = NULL;
	note[0] = 0;
	if (!depth) {
		views[++depth] = last;
		memset(&last, 0, sizeof last);
		return;
	}
	if (V->kind == L_STATIONS && V->n) {
		free(last.st);
		last = *V;
		memset(V, 0, sizeof *V);
	} else view_clear(V);
	depth--;
	if (!depth) { root_build(); if (views[0].st[views[0].n - 1].id == R_HEAD) views[0].asked = 0; }
}

/* ---- player ---- */

static uint8_t buf[NETBUF + MAD_BUFFER_GUARD];
static size_t start, end, seen;		/* unread data; the decoder works in place */
static int fresh, decoder;
static struct mad_stream ms; static struct mad_frame mf; static struct mad_synth my;
static struct conn *pending;
static int sock = -1, dsp = -1, dsprate, cur = -1, playing, half, vol = 50, underruns;
static int metaint, metaleft, metalen, metagot, brate;
static char title[256], status[128], sname[128];
static double t_play, t_retry;
static uint8_t pcm[1152], metabuf[4081];
static int plen, poff;
static int hp_a, lp1, lp2, qerr;
static size_t net_bytes;
static volatile sig_atomic_t quit;

static void on_signal(int s) { (void)s; quit = 1; }

static void say(const char *f, ...)
{
	va_list a;
	va_start(a, f);
	vsnprintf(status, sizeof status, f, a);
	va_end(a);
}

static void net_close(void)
{
	if (sock >= 0) sclose(sock);
	sock = -1;
}

static void dsp_close(void)
{
	if (dsp < 0) return;
	ioctl(dsp, SNDCTL_DSP_RESET, 0);	/* do not play out what is queued */
	close(dsp);
	dsp = -1;
	dsprate = 0;
}

static void stop(void)
{
	conn_drop(pending);
	pending = NULL;
	net_close();
	dsp_close();
	if (decoder) { mad_synth_finish(&my); mad_frame_finish(&mf); mad_stream_finish(&ms); decoder = 0; }
	start = end = seen = 0;
	plen = poff = playing = 0;
	lp1 = lp2 = qerr = 0;
	net_bytes = 0;
	title[0] = 0;
	t_retry = 0;
}

/*
 * Some servers cut an https stream after a few seconds, over and over, while
 * the same address works over http. Then change to that, if it answers.
 */
static int plain;		/* 0: as written, 1: http instead, 2: http did not work */
static double t_conn;

static void dial_station(void)
{
	char u[256];
	if (plain == 1) snprintf(u, sizeof u, "http%s", curst.url + 5);
	pending = conn_start(plain == 1 ? u : curst.url, 0);
}

static void play(const struct station *s)
{
	stop();
	if (s != &curst) curst = *s;
	cur = 0;
	sname[0] = 0;
	brate = 0;
	fresh = 1;
	mad_stream_init(&ms);
	mad_frame_init(&mf);
	mad_synth_init(&my);
	decoder = 1;
	half = 0;
	plain = 0;
	say("connecting...");
	dial_station();
}

static void adopt(void)		/* the connecting thread has finished */
{
	if (pending->fd < 0 && plain == 1) {
		plain = 2;
		t_retry = now();
	} else if (pending->fd < 0) {
		say("%s%s", pending->err[0] ? pending->err : "cannot connect", pending->hopeless ? "" : ", trying again");
		if (!pending->hopeless) t_retry = now() + RETRY;
	} else {
		sock = pending->fd;
		t_conn = now();
		metaint = metaleft = pending->metaint;
		metalen = -1;
		brate = pending->brate;
		text(sname, sizeof sname, pending->name);
		if (!playing) say("buffering...");
	}
	free(pending);
	pending = NULL;
}

static void parse_meta(void)
{
	char *t = strstr((char *)metabuf, "StreamTitle='"), *e;
	if (t && (e = strstr(t += 13, "';"))) { *e = 0; text(title, sizeof title, t); }
}

/* Take what the network has, splitting off the song titles. 0: connection lost. */
static int fill(void)
{
	for (;;) {
		ssize_t n;
		size_t room;
		if (metaint && !metaleft) {
			if (metalen < 0) {
				uint8_t c;
				n = sread(sock, &c, 1);
				if (n == 1) { metalen = c * 16; metagot = 0; }
			} else {
				n = sread(sock, metabuf + metagot, metalen - metagot);
				if (n > 0) metagot += n;
			}
			if (!n) return 0;
			if (n < 0) return errno == EAGAIN || errno == EINTR;
			if (metagot == metalen) {
				metabuf[metalen] = 0;
				if (metalen) parse_meta();
				metaleft = metaint;
				metalen = -1;
			}
			continue;
		}
		if (!(room = NETBUF - end)) return 1;
		if (metaint && room > (size_t)metaleft) room = metaleft;
		n = sread(sock, buf + end, room);
		if (!n) return 0;
		if (n < 0) return errno == EAGAIN || errno == EINTR;
		end += n;
		net_bytes += n;
		if (metaint) metaleft -= n;
	}
}

/*
 * The speaker cannot reproduce bass, it only rattles: cut it with two one-pole
 * high-pass filters. Then reduce to 8 bits, feeding the rounding error back.
 */
#define RING	32768		/* samples remembered for the spectrum */
static int16_t ring[RING];
static unsigned ringpos;

static void to_u8(const mad_fixed_t *in, uint8_t *out, int n)
{
	int k = vol * 256 / 100;
	for (int i = 0; i < n; i++) {
		int x = in[i] >> (MAD_F_FRACBITS - 15);
		if (x > 65535) x = 65535; else if (x < -65536) x = -65536;
		ring[ringpos++ % RING] = x > 32767 ? 32767 : x < -32768 ? -32768 : x;
		lp1 += ((x * 256 - lp1) >> 8) * hp_a >> 8;
		x -= lp1 >> 8;
		lp2 += ((x * 256 - lp2) >> 8) * hp_a >> 8;
		x -= lp2 >> 8;
		x = (x * k >> 8) + 32768 + qerr;
		if (x < 0) x = 0; else if (x > 65535) x = 65535;
		out[i] = x >> 8;
		qerr = x & 255;
	}
}

static int dsp_open(int rate)
{
	int v;
	dsp_close();
	if ((dsp = open(DSP, O_WRONLY | O_NONBLOCK | O_CLOEXEC)) < 0) return -1;
	v = AFMT_U8; ioctl(dsp, SNDCTL_DSP_SETFMT, &v);
	v = 1; ioctl(dsp, SNDCTL_DSP_CHANNELS, &v);
	v = rate; ioctl(dsp, SNDCTL_DSP_SPEED, &v);
	dsprate = rate;
	hp_a = (int)(65536 * 6.2832 * BASS_CUT / rate);
	return 0;
}

/* Decode one frame into pcm[]. 1: done, 0: needs more data. */
static int decode(void)
{
	for (;;) {
		int r, ns, nb, i, j, want;
		if (fresh) {
			mad_stream_buffer(&ms, buf + start, end - start);
			seen = end;
			fresh = 0;
		}
		r = mad_frame_decode(&mf, &ms);
		if (ms.next_frame) start = ms.next_frame - buf;
		if (r) {
			if (MAD_RECOVERABLE(ms.error)) continue;
			if (seen == end) return 0;
			fresh = 1;
			continue;
		}
		want = mf.header.samplerate >= 32000;
		if (want != half) {		/* takes effect with the next frame */
			half = want;
			mad_stream_options(&ms, half ? MAD_OPTION_HALFSAMPLERATE : 0);
			continue;
		}
		ns = MAD_NSBSAMPLES(&mf.header);
		nb = half ? 16 : 32;
		if (MAD_NCHANNELS(&mf.header) == 2) {
			for (i = 0; i < ns; i++)
				for (j = 0; j < nb; j++)
					mf.sbsample[0][i][j] = (mf.sbsample[0][i][j] >> 1) + (mf.sbsample[1][i][j] >> 1);
			mf.header.mode = MAD_MODE_SINGLE_CHANNEL;
		}
		mad_synth_frame(&my, &mf);
		if (!brate) brate = mf.header.bitrate / 1000;
		if ((int)my.pcm.samplerate != dsprate && dsp_open(my.pcm.samplerate)) {
			say("/dev/dsp: %s", strerror(errno));
			stop();
			cur = -1;
			return 0;
		}
		plen = my.pcm.length;
		poff = 0;
		to_u8(my.pcm.samples[0], pcm, plen);
		return 1;
	}
}

/* One round of the player. Returns 1 if there may be more to do right away. */
static int pump(void)
{
	int busy = 0;
	if (cur < 0) return 0;
	if (pending && pending->done) adopt();
	if (t_retry && now() >= t_retry && !pending) { t_retry = 0; say("connecting..."); dial_station(); }
	if (end > NETBUF - 16384 && start > NETBUF / 2) {	/* make room, rarely */
		memmove(buf, buf + start, end - start);
		end -= start;
		start = 0;
		fresh = 1;
	}
	if (sock >= 0 && !fill()) {
		net_close();
		t_retry = now() + 1;		/* the buffer lasts for a while */
		if (!plain && !strncasecmp(curst.url, "https://", 8) && now() - t_conn < 30) { plain = 1; t_retry = now(); }
	}
	if (!playing && end - start >= PREBUF) { playing = 1; say("playing"); if (!t_play) t_play = now(); }
	if (!playing) return 0;
	if (poff == plen) {
		if (!decode()) {
			if (cur < 0) return 0;
			playing = 0;
			underruns++;
			fresh = 1;
			if (sock >= 0) say("buffering...");
			return 0;
		}
		busy = 1;
	}
	if (poff < plen) {
		ssize_t w = write(dsp, pcm + poff, plen - poff);
		if (w > 0) { poff += w; busy = 1; }
	}
	return busy;
}

static void wait_for_something(int keys, int ms_max)
{
	struct pollfd p[3];
	int n = 0;
	if (keys) p[n++] = (struct pollfd){ 0, POLLIN, 0 };
	if (playing && dsp >= 0) p[n++] = (struct pollfd){ dsp, POLLOUT, 0 };
	if (sock >= 0 && end < NETBUF) p[n++] = (struct pollfd){ sock, POLLIN, 0 };
	poll(p, n, ms_max);
}

/* ---- spectrum: a 512-point fixed-point FFT, 10 bands from 60 Hz up ---- */

#define FFT_LOG	9
#define FFT_N	(1 << FFT_LOG)
#define LEVELS	56
static int level[BANDS];

static const int16_t sintab[FFT_N / 4 + 1] = {
	0, 402, 804, 1206, 1608, 2009, 2411, 2811, 3212, 3612, 4011, 4410,
	4808, 5205, 5602, 5998, 6393, 6787, 7180, 7571, 7962, 8351, 8740, 9127,
	9512, 9896, 10279, 10660, 11039, 11417, 11793, 12167, 12540, 12910, 13279, 13646,
	14010, 14373, 14733, 15091, 15447, 15800, 16151, 16500, 16846, 17190, 17531, 17869,
	18205, 18538, 18868, 19195, 19520, 19841, 20160, 20475, 20788, 21097, 21403, 21706,
	22006, 22302, 22595, 22884, 23170, 23453, 23732, 24008, 24279, 24548, 24812, 25073,
	25330, 25583, 25833, 26078, 26320, 26557, 26791, 27020, 27246, 27467, 27684, 27897,
	28106, 28311, 28511, 28707, 28899, 29086, 29269, 29448, 29622, 29792, 29957, 30118,
	30274, 30425, 30572, 30715, 30853, 30986, 31114, 31238, 31357, 31471, 31581, 31686,
	31786, 31881, 31972, 32058, 32138, 32214, 32286, 32352, 32413, 32470, 32522, 32568,
	32610, 32647, 32679, 32706, 32729, 32746, 32758, 32766, 32767,
};
static int isin(int a)		/* a: FFT_N per turn; the result is Q15 */
{
	a &= FFT_N - 1;
	if (a >= FFT_N / 2) return -isin(a - FFT_N / 2);
	return sintab[a > FFT_N / 4 ? FFT_N / 2 - a : a];
}

static int log2x8(unsigned v)	/* 8 * log2(v) */
{
	int l = 0;
	if (!v) return 0;
	while (v >> (l + 1)) l++;
	return l * 8 + (l >= 3 ? v >> (l - 3) & 7 : v << (3 - l) & 7);
}

static void spectrum(void)
{
	static int re[FFT_N], im[FFT_N];
	static const short edge[BANDS + 1] = { 60, 130, 250, 450, 750, 1200, 1900, 3000, 4700, 7200, 11000 };
	int i, j, k, s, b, delay = 0, hz = dsprate ? dsprate : 22050;
	unsigned from;

	if (!playing) { for (b = 0; b < BANDS; b++) level[b] = level[b] > 14 ? level[b] - 14 : 0; return; }
	if (ioctl(dsp, SNDCTL_DSP_GETODELAY, &delay)) delay = 0;
	delay += plen - poff;
	if (delay < 0 || delay > RING - FFT_N) delay = 0;
	from = ringpos - delay - FFT_N;
	for (i = 0; i < FFT_N; i++) {	/* Hann window, bit-reversed order */
		for (j = 0, k = 0; k < FFT_LOG; k++) j |= (i >> k & 1) << (FFT_LOG - 1 - k);
		re[j] = ring[(from + i) % RING] * ((32767 - isin(i + FFT_N / 4)) >> 1) >> 15;
		im[j] = 0;
	}
	for (s = 1; s < FFT_N; s *= 2)
		for (k = 0; k < s; k++) {
			int c = isin(k * (FFT_N / 2 / s) + FFT_N / 4), d = -isin(k * (FFT_N / 2 / s));
			for (i = k; i < FFT_N; i += 2 * s) {
				int xr = (re[i + s] * c - im[i + s] * d) >> 15, xi = (re[i + s] * d + im[i + s] * c) >> 15;
				re[i + s] = (re[i] - xr) >> 1; im[i + s] = (im[i] - xi) >> 1;
				re[i] = (re[i] + xr) >> 1; im[i] = (im[i] + xi) >> 1;
			}
		}
	for (b = 0; b < BANDS; b++) {
		unsigned m = 0;
		int lo = edge[b] * FFT_N / hz, hi = edge[b + 1] * FFT_N / hz, l;
		if (lo < 1) lo = 1;
		if (hi <= lo) hi = lo + 1;
		for (i = lo; i < hi && i < FFT_N / 2; i++) {
			unsigned p = re[i] * re[i] + im[i] * im[i];
			if (p > m) m = p;
		}
		/* 48 dB below full scale and up; music falls off towards the treble, so lift it */
		l = (log2x8(m) - 80) * 7 / 16 + b;
		if (l > LEVELS) l = LEVELS;
		if (l < 1) l = 1;
		level[b] = l > level[b] - 5 ? l : level[b] - 5;
	}
}

/* ---- screen, laid out like cliamp ---- */

enum { C_GREEN = 1, C_YELLOW, C_RED, C_DIM, C_TEXT };
#define DIM	COLOR_PAIR(C_DIM)
#define TEXT	(COLOR_PAIR(C_TEXT) | A_BOLD)
#define GREEN	COLOR_PAIR(C_GREEN)
#define YELLOW	COLOR_PAIR(C_YELLOW)
#define RED	COLOR_PAIR(C_RED)
static const char *prompt;	/* a line of text is being typed */
static char typed[60];
static unsigned char glyphs[65536 / 8];
static int anyglyph = 1;

/*
 * The 8x8 console font leaves no space between the lines. While the player
 * runs, give every character a blank row above and below (24 lines instead of
 * 30); lines and blocks are stretched instead, so that they stay solid.
 */
static uint8_t oldfont[512 * 32];
static struct console_font_op oldop;

static void font_restore(void)
{
	if (!oldop.charcount) return;
	oldop.op = KD_FONT_OP_SET;
	ioctl(1, KDFONTOP, &oldop);
	oldop.charcount = 0;
}

static void font_taller(const struct unipair *e, int n)
{
	static uint8_t f[512 * 32];
	struct console_font_op op = { .op = KD_FONT_OP_GET, .width = 32, .height = 32, .charcount = 512, .data = oldfont };
	if (ioctl(1, KDFONTOP, &op) || op.width != 8 || op.height != 8) return;
	oldop = op;
	for (unsigned i = 0; i < op.charcount; i++) memcpy(f + i * 32 + 1, oldfont + i * 32, 8);
	for (int i = 0; i < n; i++) {
		unsigned u = e[i].unicode, g = e[i].fontpos;
		uint8_t *d = f + g * 32;
		if (g >= op.charcount || u < 0x2500 || u > 0x2593) continue;
		if (u >= 0x2581 && u <= 0x2588) {		/* eighths of a block */
			int h = ((u - 0x2580) * 10 + 4) / 8;
			memset(d, 0, 10 - h);
			memset(d + 10 - h, 0xff, h);
		} else if (u >= 0x2591) { d[0] = d[2]; d[9] = d[1]; }	/* shades */
		else { d[0] = d[1]; d[9] = d[8]; }
	}
	op.op = KD_FONT_OP_SET;
	op.height = 10;
	op.data = f;
	if (ioctl(1, KDFONTOP, &op)) oldop.charcount = 0;
}

/* On the Linux console ask which characters the loaded font has. */
static void load_glyphs(int taller)
{
	static struct unipair e[4096];
	struct unimapdesc d = { 4096, e };
	const char *term = getenv("TERM");
	if (!term || strcmp(term, "linux") || ioctl(1, GIO_UNIMAP, &d)) return;
	anyglyph = 0;
	for (int i = 0; i < d.entry_ct; i++) glyphs[e[i].unicode / 8] |= 1 << e[i].unicode % 8;
	translit = !(glyphs[0x456 / 8] >> 0x456 % 8 & 1);
	if (taller) font_taller(e, d.entry_ct);
}

static wchar_t glyph(wchar_t c)
{
	static const wchar_t alt[][2] = { {L'▸',L'►'},{L'▶',L'►'},{L'●',L'•'},{L'◌',L'○'},{L'━',L'─'},{L'—',L'-'},
		{L'▁',L' '},{L'▂',L' '},{L'▃',L'▄'},{L'▅',L'▄'},{L'▆',L'▄'},{L'▇',L'█'} };
	if (c < 0x7f || anyglyph) return c;
	if (c < 0x10000 && glyphs[c / 8] >> c % 8 & 1) return c;
	for (size_t i = 0; i < sizeof alt / sizeof *alt; i++) if (alt[i][0] == c) return alt[i][1];
	return L'?';
}

/* Write s at x, cut to w cells; with pad, blank the rest of them. Returns the cells used. */
static int put(int y, int x, int w, attr_t a, const char *s, int pad)
{
	wchar_t t[256];
	int n, i;
	if (w <= 0) return 0;
	if (w > 255) w = 255;
	n = mbstowcs(t, s, w);
	if (n < 0) n = 0;
	for (i = 0; i < n; i++) t[i] = glyph(t[i]);
	if (pad) for (; i < w; i++) t[i] = L' ';
	attrset(a);
	mvaddnwstr(y, x, t, i);
	return n;
}

/*
 * cliamp takes the colors of the terminal. The console has the bare VGA ones,
 * so set softer shades (Flexoki) for the time the player runs.
 */
static void colors(int on)
{
	static const char set[] = "\033]P1d14d41\033]P2879a39\033]P3d0a215\033]P78f8c85"
		"\033]P9d14d41\033]PA879a39\033]PBd0a215\033]PFfffcf0", reset[] = "\033]R";
	const char *term = getenv("TERM");
	if (!term || strcmp(term, "linux")) return;
	if (write(1, on ? set : reset, on ? sizeof set - 1 : sizeof reset - 1) < 0) return;
}

/* Does the font have most of these characters? Arabic, for one, it has not. */
static int readable(const char *s)
{
	wchar_t t[80];
	int n = mbstowcs(t, s, 80), bad = 0, i;
	if (anyglyph) return 1;
	for (i = 0; i < n; i++) if (glyph(t[i]) == L'?' && t[i] != L'?') bad++;
	return n > 0 && bad * 4 <= n;
}

static int cells(const char *s) { int n = mbstowcs(NULL, s, 0); return n < 0 ? 0 : n; }
/* w cells of the same character */
static void line(int y, int x, int w, attr_t a, wchar_t c)
{
	wchar_t t[256];
	if (w > 255) w = 255;
	if (w <= 0) return;
	wmemset(t, glyph(c), w);
	attrset(a);
	mvaddnwstr(y, x, t, w);
}

static void meter(int y, int x, int v, int max, const char *s)
{
	int n = v * 12 / max;
	if (n > 12) n = 12;
	line(y, x, n, GREEN, L'▆');
	line(y, x + n, 12 - n, DIM, L'▁');
	put(y, x + 13, 5, DIM, s, 1);
}

/* Like a marquee when the text does not fit. */
static void marquee(int y, int x, int w, attr_t a, const char *s)
{
	char t[600];
	int n = cells(s), off;
	const char *p = t;
	if (n <= w) { put(y, x, w, a, s, 1); return; }
	snprintf(t, sizeof t, "%s   %s", s, s);
	off = (long)(now() * 3) % (n + 3);
	while (off--) { p++; while ((*p & 0xc0) == 0x80) p++; }
	put(y, x, w, a, p, 1);
}

/*
 * The bars change ten times a second, and refresh() takes 36 ms on the Jornada.
 * So they are written to the terminal directly, only the cells that changed;
 * curses believes that this part of the screen is blank and leaves it alone.
 */
static int forget_bars;

static void draw_spectrum(int y, int x, int w)
{
	static const wchar_t part[] = L" ▁▂▃▄▅▆▇█";
	static const char color[] = { 7, 2, 3, 1 };
	static uint8_t shown[BANDS][VIS_ROWS];		/* height + 16 * color */
	static char o[8192];
	if (forget_bars) { memset(shown, 0, sizeof shown); forget_bars = 0; }
	int bw = (w - BANDS + 1) / BANDS, extra = (w - BANDS + 1) % BANDS, n = 2, i;

	memcpy(o, "\0337", 2);				/* save the cursor and the color */
	for (int b = 0; b < BANDS; b++) {
		int len = bw + (b < extra), l = cur < 0 ? 1 : (level[b] * VIS_ROWS * 8 + LEVELS - 1) / LEVELS;
		for (int r = 0; r < VIS_ROWS; r++) {
			int h = l - r * 8, c = cur < 0 ? 0 : r * 10 >= VIS_ROWS * 6 ? 3 : r * 10 >= VIS_ROWS * 3 ? 2 : 1;
			char g[MB_LEN_MAX + 1];
			h = h < 0 ? 0 : h > 8 ? 8 : h;
			if (!h) c = 0;
			if (shown[b][r] == (h | c << 4) || n > (int)sizeof o - 32 - len * 4) continue;
			shown[b][r] = h | c << 4;
			n += sprintf(o + n, "\033[%d;%dH\033[0;3%dm", y + VIS_ROWS - r, x + 1, color[c]);
			i = wctomb(g, glyph(part[h]));
			for (int k = 0; k < len; k++, n += i) memcpy(o + n, g, i);
		}
		x += len + 1;
	}
	if (n == 2) return;
	memcpy(o + n, "\0338", 2);
	for (i = 0, n += 2; i < n; ) {
		ssize_t k = write(1, o + i, n - i);
		if (k <= 0) break;
		i += k;
	}
}

static void heading(int y, int x, int w, const char *name, attr_t a, const char *right)
{
	int n;
	line(y, x, w, DIM, L'─');
	n = put(y, x + 3, w - 3, a, name, 0) + 3;
	mvaddch(y, x + 2, ' ');
	mvaddch(y, x + n, ' ');
	if (*right) { n = cells(right); mvaddch(y, x + w - n - 1, ' '); put(y, x + w - n, n, DIM, right, 0); }
}

/* What the keys in the bottom line do when they are touched */
static struct { int from, to, key; } zone[10];
static int zones, upnext;	/* upnext: the row of the first station in "Up next" */

static void key(int y, int *x, const char *k, const char *what, int code)
{
	int from = *x;
	*x += put(y, *x, COLS - 3 - *x, TEXT, k, 0) + 1;
	*x += put(y, *x, COLS - 3 - *x, DIM, what, 0) + 2;
	zone[zones].from = from - 1;
	zone[zones].to = *x - 1;
	zone[zones++].key = code;
}

/*
 * Two screens, as in cliamp: the playlist with the bars and the settings
 * beside it, and the source, where a list takes all the room.
 */
#define PLAYLIST (V->kind == L_STATIONS)
#define VIS	(PLAYLIST ? VIS_ROWS : 0)
#define PANE	24			/* width of the settings */
#define Y_VIS	3
#define Y_BAR	(Y_VIS + VIS)
#define Y_LIST	(Y_BAR + 2)
#define ROWS	(LINES - Y_LIST - 2)

static void draw_list(int w)
{
	struct view *v = V;
	char t[200];
	int i, pos = 0, all = 0;

	for (i = 0; i < v->n; i++) if (v->st[i].id != R_HEAD) { all++; if (i <= v->sel) pos++; }
	snprintf(t, sizeof t, "%d/%d%s", pos, all, v->more ? "+" : "");
	heading(Y_LIST - 1, 3, w, PLAYLIST ? "Playlist" : v->title, YELLOW | A_BOLD, all ? t : "");
	if (v->sel < v->top) v->top = v->sel;
	if (v->sel >= v->top + ROWS) v->top = v->sel - ROWS + 1;
	if (v->top && v->st[v->top - 1].id == R_HEAD && v->sel - v->top < ROWS - 1 && v->sel == v->top) v->top--;
	for (i = 0; i < ROWS && v->top + i < v->n; i++) {
		struct station *s = &v->st[v->top + i];
		int y = Y_LIST + i, on = cur >= 0 && is_station(s) && !strcmp(s->url, curst.url), x;
		attr_t a = on ? GREEN | A_BOLD : v->top + i == v->sel ? YELLOW | A_BOLD : COLOR_PAIR(C_TEXT);
		int end = 3 + w;
		if (s->id == R_HEAD) { if (s->name[0]) heading(y, 5, w - 2, s->name, DIM, ""); continue; }
		if (!on && v->top + i != v->sel) a = TEXT;
		if (v->top + i == v->sel) put(y, 3, 1, YELLOW | A_BOLD, "▸", 0);
		if (on) put(y, 4, 1, GREEN | A_BOLD, "▶", 0);
		x = 6;
		if (PLAYLIST) {
			snprintf(t, sizeof t, "%3d", v->top + i + 1);
			put(y, 5, 3, DIM, t, 0);
			x = 9;
		} else end = 49;
		/* columns: the name, the bitrate, the country or a count */
		x += put(y, x, end - x - 7, a, s->name, 0) + 1;
		if (s->id == R_STATION && is_mine(s->url)) put(y, x, 1, RED | A_BOLD, "♥", 0);
		if (s->rate > 0) { snprintf(t, sizeof t, "%4d", s->rate % 10000); put(y, end - 4, 4, DIM, t, 0); }
		if (!PLAYLIST) put(y, 52, COLS - 3 - 52, DIM, s->info, 0);
	}
}

static void draw(int full)
{
	int w = COLS - 6, xs = COLS - 3 - PANE, i, x, sec = t_play ? (int)(now() - t_play) : 0;
	char t[300], clock[32];
	const char *st_text;
	attr_t st_attr = GREEN | A_BOLD;
	static double t_rate;
	static size_t last_bytes;
	static int rate;
	struct view *v = V;
	static int vis = -1;
	static double t_slow;

	if (vis != VIS) {			/* the list moves up or down */
		vis = VIS;
		forget_bars = 1;
		clearok(stdscr, TRUE);
		full = 1;
	}
	if (full) {
		erase();
		put(0, 3, w, GREEN | A_BOLD, "J O R N A D A   R A D I O", 0);
		put(0, COLS - 3 - (PLAYLIST ? 10 : 8), 10, DIM, PLAYLIST ? "[Playlist]" : "[Source]", 0);
		draw_list(PLAYLIST ? w - PANE - 3 : w);
		if (PLAYLIST) {
			static const char *const name[] = { "SRC", "VOL", "BUF", "EQ", "OUT", "NET" };
			int k, y;
			heading(Y_LIST - 1, xs, PANE, "Settings", TEXT, "");
			for (k = 0; k < 6; k++) put(Y_LIST + k, xs, 3, DIM, name[k], 0);
			put(Y_LIST, xs + 6, PANE - 6, COLOR_PAIR(C_TEXT), v->title, 0);
			put(Y_LIST + 3, xs + 6, PANE - 6, DIM, "Bass cut 250 Hz", 0);
			k = cur >= 0 ? find_row(v, curst.url, -1) : -1;
			if (k < 0) k = v->sel - 1;		/* nothing plays: Enter starts here */
			heading(Y_LIST + 7, xs, PANE, "Up next", TEXT, "");
			upnext = k + 1;
			for (y = Y_LIST + 8, k++; y < Y_LIST + 11 && y < LINES - 2 && k < v->n; y++, k++) {
				snprintf(t, sizeof t, "%02d", y - Y_LIST - 7);
				put(y, xs, 2, DIM, t, 0);
				put(y, xs + 4, PANE - 4, COLOR_PAIR(C_TEXT), v->st[k].name, 0);
			}
		}
		x = 3;
		if (prompt) {
			x += put(LINES - 2, x, w, YELLOW | A_BOLD, prompt, 0);
			x += put(LINES - 2, x, COLS - 3 - x, TEXT, typed, 0);
			put(LINES - 2, x, 1, TEXT, "_", 0);
		} else if (note[0]) put(LINES - 2, x, w, YELLOW, note, 0);
		else {
			int on_station = v->n && lists_stations(v) && is_station(&v->st[v->sel]);
			zones = 0;		/* a note above leaves them: f twice removes */
			if (depth || last.n) key(LINES - 2, &x, "Esc", !depth ? "Playlist" : depth == 1 ? "Source" : "Back", 27);
			key(LINES - 2, &x, "Enter", on_station ? "Play" : "Open", '\n');
			key(LINES - 2, &x, "Space", cur < 0 ? "Start" : "Stop", ' ');
			key(LINES - 2, &x, "-", "Vol", '-');
			zone[zones - 1].to = x - 3;		/* the right half of "- Vol +" is louder */
			x--;
			key(LINES - 2, &x, "+", "", '+');
			zone[zones - 1].from -= 2;
			x--;
			key(LINES - 2, &x, "/", lists_stations(v) ? "Search" : "Find", '/');
			if (v->kind == L_COUNTRIES) key(LINES - 2, &x, "f", "My country", 'f');
			if (on_station) key(LINES - 2, &x, "f", is_mine(v->st[v->sel].url) ? "Remove" : "Add", 'f');
			key(LINES - 2, &x, "q", "Quit", 'q');
		}
	}

	spectrum();
	if (!full && now() - t_slow < 0.45) { if (VIS) draw_spectrum(Y_VIS, 3, w); return; }
	t_slow = now();

	/* what plays, and how */
	if (cur < 0) { st_text = "■ Stopped"; st_attr = DIM; }
	else if (playing) st_text = "● Streaming";
	else if (sock >= 0) st_text = "◌ Buffering...";
	else if (t_retry) { st_text = "◌ Reconnecting"; st_attr = YELLOW | A_BOLD; }
	else if (pending) st_text = "◌ Connecting...";
	else { st_text = "■ Failed"; st_attr = RED | A_BOLD; }
	put(1, 3, 2, YELLOW, "♫", 0);
	marquee(1, 5, w - 20, TEXT, cur < 0 ? "No station playing" : title[0] ? title : curst.name);
	put(1, COLS - 3 - 17, 17 - cells(st_text), DIM, "", 1);
	put(1, COLS - 3 - cells(st_text), 17, st_attr, st_text, 0);

	if (cur >= 0 && !playing && sock < 0 && status[0] && (t_retry || !pending))
		put(2, 5, w - 16, YELLOW, status, 1);
	else if (cur >= 0) {
		i = 5;
		if (brate) { snprintf(t, sizeof t, "%d kbps MP3", brate); i += put(2, i, w - 16, COLOR_PAIR(C_TEXT), t, 0); }
		snprintf(t, sizeof t, "%s%s", brate ? " · " : "", title[0] ? curst.name : strcasecmp(sname, curst.name) ? sname : "");
		put(2, i, w - 13 - i, DIM, strlen(t) > 4 ? t : "", 1);
	} else put(2, 5, w - 16, DIM, "", 1);
	if (cur < 0) strcpy(clock, "00:00 / --:--");
	else if (sec < 3600) snprintf(clock, sizeof clock, "%02d:%02d / LIVE", sec / 60, sec % 60);
	else snprintf(clock, sizeof clock, "%d:%02d:%02d / LIVE", sec / 3600, sec / 60 % 60, sec % 60);
	put(2, COLS - 3 - cells(clock), 16, DIM, clock, 0);

	if (playing) {
		line(Y_BAR, 3, (w - 11) / 2, YELLOW, L'━');
		put(Y_BAR, 3 + (w - 11) / 2, 11, YELLOW, " STREAMING ", 0);
		line(Y_BAR, 3 + (w - 11) / 2 + 11, w - 11 - (w - 11) / 2, YELLOW, L'━');
	} else {
		put(Y_BAR, 3, 1, cur < 0 ? YELLOW : DIM, cur < 0 ? "●" : "─", 0);
		line(Y_BAR, 4, w - 1, DIM, L'─');
	}

	/* settings: beside the playlist, or in one line below the keys */
	if (net_bytes < last_bytes) { last_bytes = 0; rate = 0; t_rate = now(); }	/* another station */
	if (now() - t_rate >= 5) { rate = (net_bytes - last_bytes) / (now() - t_rate) / 1024 + 0.5; last_bytes = net_bytes; t_rate = now(); }
	{
		char vt[16], bt[16], net[48] = "-", out[32] = "-";
		int d = brate && cur >= 0 ? (int)((end - start) * 8 / 100 / brate) : 0, y = Y_LIST;	/* tenths of a second */
		snprintf(vt, sizeof vt, "%d%%", vol);
		snprintf(bt, sizeof bt, "%d.%d s", d / 10, d % 10);
		if (dsprate) snprintf(out, sizeof out, "%d.%d kHz mono", dsprate / 1000, dsprate / 100 % 10);
		if (cur >= 0) snprintf(net, sizeof net, "↓ %d.%d MB %d KB/s", (int)(net_bytes >> 20), (int)((net_bytes & 0xfffff) * 10 >> 20), rate);
		if (PLAYLIST) {
			meter(y + 1, xs + 6, vol, 100, vt);
			meter(y + 2, xs + 6, end - start, 96 * 1024, bt);
			put(y + 4, xs + 6, PANE - 6, DIM, out, 1);
			put(y + 5, xs + 6, PANE - 6, DIM, net, 1);
		} else {
			y = LINES - 1;
			put(y, 3, 4, DIM, "VOL", 0);
			meter(y, 7, vol, 100, vt);
			if (cur >= 0) {
				put(y, 28, 4, DIM, "BUF", 0);
				meter(y, 32, end - start, 96 * 1024, bt);
				put(y, 53, 4, DIM, "NET", 0);
				put(y, 57, COLS - 3 - 57, DIM, net, 1);
			}
		}
	}
	move(LINES - 1, 0);
	refresh();
	if (VIS) draw_spectrum(Y_VIS, 3, w);
}

/* ---- last station and volume ---- */

static const char *state_file(void)
{
	static char p[256];
	const char *home = getenv("HOME");
	if (!home || !strcmp(home, "/")) home = "/root";	/* the shell on the console has HOME=/ */
	snprintf(p, sizeof p, "%s/.radiorc", home);
	return p;
}

static char lastlist[512];	/* "query|title" */

static void load_state(void)
{
	char l[600], *p;
	FILE *f = fopen(state_file(), "r");
	if (!f) return;
	while (fgets(l, sizeof l, f)) {
		if (!(p = strchr(l, ' '))) continue;
		*p++ = 0;
		p = trim(p);
		if (!strcmp(l, "volume") && atoi(p) >= 0 && atoi(p) <= 100) vol = atoi(p);
		else if (!strcmp(l, "name")) snprintf(curst.name, sizeof curst.name, "%s", p);
		else if (!strcmp(l, "station")) snprintf(curst.url, sizeof curst.url, "%s", p);
		else if (!strcmp(l, "list")) snprintf(lastlist, sizeof lastlist, "%s", p);
		else if (!strcmp(l, "country") && strlen(p) > 3) { snprintf(homecc, sizeof homecc, "%.2s", p); snprintf(homename, sizeof homename, "%s", p + 3); }
	}
	fclose(f);
}

static void save_state(void)
{
	FILE *f = fopen(state_file(), "w");
	if (!f) return;
	fprintf(f, "volume %d\n", vol);
	if (curst.url[0]) fprintf(f, "name %s\nstation %s\n", curst.name, curst.url);
	{
		const struct view *p = V->kind == L_STATIONS ? V : &last;
		if (p->n) fprintf(f, "list %s|%s\n", p->query, p->title);
	}
	if (homecc[0]) fprintf(f, "country %s %s\n", homecc, homename);
	fclose(f);
}

static void tune(const struct station *s) { t_play = 0; play(s); }

/* n and p: the neighbour of the playing station in the list on the screen */
static void step(int d)
{
	int i, k;
	if (!lists_stations(V) || !V->n) return;
	i = V->sel;
	if (cur >= 0 && strcmp(V->st[i].url, curst.url) && find_row(V, curst.url, -1) >= 0) i = find_row(V, curst.url, -1);
	for (k = 0; k < V->n; k++) {
		i = (i + d + V->n) % V->n;
		if (is_station(&V->st[i])) { V->sel = i; tune(&V->st[i]); return; }
	}
}

/* My stations or the catalogue of the source screen, as the playlist */
static void open_section(int id)
{
	struct view *from = V, *to = push(L_STATIONS, id == R_MINE ? "My stations" : "Catalog");
	to->more = id == R_STATION ? from->more : 0;
	to->mine = id == R_MINE;
	for (int i = 0; i < from->n; i++) {
		struct station *r, *f = &from->st[i];
		if (f->id != id || !(r = add_row(to, "", "", ""))) continue;
		*r = *f;
		if (i == from->sel) to->sel = to->n - 1;
	}
}

/* Start like cliamp: with the playlist of the last time, not with the catalogue. */
static void open_first(void)
{
	char *t = strchr(lastlist, '|');
	int i;
	if (t) *t++ = 0;
	if (t && (lastlist[0] || !strcmp(t, "Catalog"))) {
		struct view *v = push(L_STATIONS, t);
		snprintf(v->query, sizeof v->query, "%s", lastlist);
		ask();
	} else if (views[0].st[views[0].sel].id == R_MINE) {
		open_section(R_MINE);
		if ((i = find_row(V, curst.url, -1)) >= 0) V->sel = i;
	} else if (homecc[0]) browse(homename, "countrycode", homecc);
}

static void enter(void)
{
	struct station s;
	if (!V->n) return;
	s = V->st[V->sel];
	if (V->kind == L_TAGS) { browse(s.name, "tagExact=true&tag", s.url); return; }
	if (V->kind == L_COUNTRIES) {
		browse(s.name, "countrycode", s.url);
		return;
	}
	switch (s.id) {
	case R_STATION: case R_MINE:
		if (V->kind == L_ROOT) {
			open_section(s.id);
		}
		tune(&V->st[V->sel]);
		break;
	case R_HOME: browse(homename, "countrycode", homecc); break;
	case R_COUNTRIES: push(L_COUNTRIES, "Countries"); ask(); break;
	case R_TAGS: push(L_TAGS, "Genres & tags"); ask(); break;
	}
}

/*
 * The stylus: gpm reports where it went down and where it was lifted. A touch chooses
 * a row, a touch of the chosen one is Enter, and moving up or down scrolls the list.
 * Returns the key that does the same.
 */
static int touch(void)
{
	static int down = -1;
	int w = PLAYLIST ? COLS - 6 - PANE - 3 : COLS - 6, side = PLAYLIST ? COLS - 3 - PANE : COLS, y, d, i;
	int vx = PLAYLIST ? side + 6 : 7, vy = PLAYLIST ? Y_LIST + 1 : LINES - 1;	/* the volume */
	MEVENT m;

	if (getmouse(&m) != OK) return 0;
	if (m.bstate & BUTTON1_PRESSED) { down = m.y; return 0; }
	if (!(m.bstate & BUTTON1_RELEASED) || down < 0) return 0;
	y = down;
	d = y - m.y;
	down = -1;
	if (y == LINES - 2) {
		for (i = 0; i < zones; i++) if (m.x >= zone[i].from && m.x < zone[i].to) return zone[i].key;
		return 0;
	}
	if (y == vy && m.x >= vx - 1 && m.x <= vx + 12) {
		vol = ((m.x - vx) * 20 + 5) / 11 * 5;
		vol = vol < 0 ? 0 : vol > 100 ? 100 : vol;
		return 0;
	}
	if (PLAYLIST && m.x >= side && y >= Y_LIST + 8 && y < Y_LIST + 11) {
		i = upnext + y - Y_LIST - 8;
		if (i >= V->n || !is_station(&V->st[i])) return 0;
		V->sel = i;
		return '\n';
	}
	if (y < Y_LIST || y >= Y_LIST + ROWS || m.x > 3 + w) return 0;
	if (abs(d) > 1) {
		V->top += d;
		if (V->top > V->n - ROWS) V->top = V->n - ROWS;
		if (V->top < 0) V->top = 0;
		if (V->sel < V->top) V->sel = V->top;
		if (V->sel >= V->top + ROWS) V->sel = V->top + ROWS - 1;
		return 0;
	}
	i = V->top + y - Y_LIST;
	if (i >= V->n || V->st[i].id == R_HEAD) return 0;
	if (i == V->sel) return '\n';
	V->sel = i;
	return 0;
}

/* The commands work in the Ukrainian layout as well: the key that is there on a US one. */
static int us_key(int k)
{
	static const struct { wchar_t c; char key; } map[] = {
		{ L'й', 'q' }, { L'т', 'n' }, { L'з', 'p' }, { L'а', 'f' }, { L'о', 'j' }, { L'л', 'k' }, { L'.', '/' } };
	int utf8 = k >= 0xc0 && k < 0xe0;
	if (utf8) k = (k & 0x1f) << 6 | (getch() & 0x3f);
	else if (k != '.') return k;		/* also the arrows and such */
	for (size_t i = 0; i < sizeof map / sizeof *map; i++)
		if (map[i].c == k) return map[i].key;
	return 0;
}

static void typed_done(void)
{
	char t[80];
	if (!typed[0]) return;
	if (V->kind == L_COUNTRIES || V->kind == L_TAGS) {	/* to the next row with this text */
		for (int i = 1; i <= V->n; i++) {
			int k = (V->sel + i) % V->n;
			if (strcasestr(V->st[k].name, typed)) { V->sel = k; return; }
		}
		notify("Not found: %s", typed);
		return;
	}
	if (V->kind == L_STATIONS && strstr(V->query, "&name=")) back();	/* a new search replaces the old one */
	snprintf(t, sizeof t, "Search: %s", typed);
	browse(t, "name", typed);
}

static void ui(int autoplay)
{
	double t_draw = 0;
	int full = 1, k;

	colors(1);
	initscr();
	cbreak();
	noecho();
	keypad(stdscr, TRUE);
	nodelay(stdscr, TRUE);
	set_escdelay(25);
	curs_set(0);
	if (getenv("TERM") && !strcmp(getenv("TERM"), "linux")) {	/* elsewhere the mouse is for copying text */
		mouseinterval(0);
		mousemask(BUTTON1_PRESSED | BUTTON1_RELEASED, NULL);
	}
	if (has_colors()) {
		start_color();
		init_pair(C_GREEN, COLOR_GREEN, COLOR_BLACK);
		init_pair(C_YELLOW, COLOR_YELLOW, COLOR_BLACK);
		init_pair(C_RED, COLOR_RED, COLOR_BLACK);
		init_pair(C_DIM, COLOR_WHITE, COLOR_BLACK);
		init_pair(C_TEXT, COLOR_WHITE, COLOR_BLACK);
	}
	if (autoplay) tune(&curst); else open_first();
	while (!quit) {
		while ((k = getch()) != ERR) {
			int from = V->sel;
			struct view *was = V;
			full = 1;
			if (prompt) {
				size_t n = strlen(typed);
				MEVENT m;
				if (k == KEY_MOUSE && getmouse(&m) == OK && m.bstate & BUTTON1_PRESSED) prompt = NULL;
				if (k == '\n' || k == '\r' || k == KEY_ENTER) { prompt = NULL; typed_done(); }
				else if (k == 27) prompt = NULL;
				else if (k == KEY_BACKSPACE || k == 127 || k == 8) { if (!n) prompt = NULL; else { while (n > 1 && (typed[n - 1] & 0xc0) == 0x80) n--; typed[n - 1] = 0; } }
				else if (((k >= 32 && k < 127) || (k >= 0x80 && k < 0x100)) && n + 1 < sizeof typed) { typed[n] = k; typed[n + 1] = 0; }
				continue;
			}
			switch (k == KEY_MOUSE ? touch() : us_key(k)) {
			case KEY_UP: case 'k': V->sel--; break;
			case KEY_DOWN: case 'j': V->sel++; break;
			case KEY_PPAGE: V->sel -= ROWS; break;
			case KEY_NPAGE: V->sel += ROWS; break;
			case KEY_HOME: V->sel = 0; break;
			case KEY_END: V->sel = V->n - 1; break;
			case '\n': case '\r': case KEY_ENTER: enter(); break;
			case 27: case KEY_BACKSPACE: case 127: case 8: back(); break;
			case '/': prompt = lists_stations(V) ? "Search: " : "Find: "; typed[0] = 0; break;
			case 'f': if (V->n && V->kind == L_COUNTRIES) {		/* keep it on the first screen */
				snprintf(homecc, sizeof homecc, "%.2s", V->st[V->sel].url);
				snprintf(homename, sizeof homename, "%s", V->st[V->sel].name);
				notify("%s is now on the source screen", homename);
			} else if (V->n && lists_stations(V) && is_station(&V->st[V->sel])) {
				static char armed[256];		/* removing takes two presses */
				static double t_f;
				double gap = now() - t_f;
				t_f = now();
				if (gap < 0.25) break;		/* the key is held down */
				struct station c = V->st[V->sel];
				if ((strcmp(armed, c.url) || now() - t_note > 4) && is_mine(c.url)) {
					snprintf(armed, sizeof armed, "%s", c.url);
					notify("Press f again to remove from my stations: %s", c.name);
					break;
				}
				armed[0] = 0;
				favorite(&c);
				if (V->mine && !V->n) {
					char keep[sizeof note];
					strcpy(keep, note);
					back();
					notify("%s", keep);
				}
			} break;
			case ' ':
				if (cur >= 0) { stop(); cur = -1; t_play = 0; sname[0] = 0; say("stopped"); }
				else if (curst.url[0]) tune(&curst);
				else enter();
				break;
			case 'n': step(1); break;
			case 'p': step(-1); break;
			case '+': case '=': case KEY_RIGHT: vol = vol > 95 ? 100 : vol + 5; break;
			case '-': case '_': case KEY_LEFT: vol = vol < 5 ? 0 : vol - 5; break;
			case 'q': case 'Q': quit = 1; break;
			}
			if (V->sel >= V->n) V->sel = V->n - 1;
			if (V->sel < 0) V->sel = 0;
			for (int d = was == V && V->sel < from ? -1 : 1; V->n && V->st[V->sel].id == R_HEAD; V->sel += d)
				if (V->sel + d < 0 || V->sel + d >= V->n) d = -d;	/* headings cannot be chosen */
			if (V->more && !asking && V->sel >= V->n - 5) ask();
		}
		if (!depth && !V->asked) { ask(); full = 1; }
		if (asking && asking->done) { answered(); full = 1; }
		if (note[0] && !asking && now() - t_note > 4) { note[0] = 0; full = 1; }
		for (k = 0; k < 4 && pump(); k++) ;
		if (full || now() - t_draw >= (playing ? 0.1 : 0.5)) {
			draw(full);
			full = 0;
			t_draw = now();
		}
		if (!k) wait_for_something(1, 100);
	}
	colors(0);
	endwin();
}

static void no_screen(int secs)
{
	char s0[128] = "", t0[256] = "";
	double t = now();
	play(&curst);
	while (!quit && cur >= 0 && (!secs || now() - t < secs)) {
		if (strcmp(s0, status)) { snprintf(s0, sizeof s0, "%s", status); printf("%s\n", s0); fflush(stdout); }
		if (strcmp(t0, title)) { snprintf(t0, sizeof t0, "%s", title); printf("%s\n", t0); fflush(stdout); }
		if (!pump()) wait_for_something(0, 200);
	}
	if (cur < 0) printf("%s\n", status);
	printf("%d underruns\n", underruns);
}

int main(int argc, char **argv)
{
	int opt, nogui = 0, secs = 0, v = -1;
	FILE *f;

	setlocale(LC_CTYPE, "");
	while ((opt = getopt(argc, argv, "nl:t:v:")) != -1) {
		if (opt == 'n') nogui = 1;
		else if (opt == 'l') snprintf(minefile, sizeof minefile, "%s", optarg);
		else if (opt == 't') secs = atoi(optarg);
		else if (opt == 'v') v = atoi(optarg);
		else { fprintf(stderr, "usage: radio [-v 0..100] [-l stations.txt] [-n [-t seconds]] [http://station]\n"); return 2; }
	}
	load_glyphs(!nogui);
	load_state();
	if (optind < argc) {
		text(curst.name, sizeof curst.name, argv[optind]);
		snprintf(curst.url, sizeof curst.url, "%s", argv[optind]);
	} else if (nogui && !curst.url[0]) { fprintf(stderr, "radio: which station?\n"); return 2; }
	if (!(f = fopen(minefile, "r"))) {
		if ((f = fopen(minefile, "w"))) fputs(HEADER, f);	/* how to add stations by hand */
	}
	if (f) fclose(f);
	root_build();
	if (curst.url[0] && find_row(V, curst.url, -1) >= 0) V->sel = find_row(V, curst.url, -1);
	if (v >= 0 && v <= 100) vol = v;
	signal(SIGPIPE, SIG_IGN);
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	signal(SIGHUP, on_signal);
	if (nogui) no_screen(secs);
	else { ui(optind < argc); font_restore(); if (optind >= argc) save_state(); }
	stop();
	return 0;
}
