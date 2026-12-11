/*
 * sxset - the SX-ELKS Settings program.
 *
 * One window with four pages (tabs):
 *   Desktop    wallpaper and desktop colour, with a small picture of
 *              the screen
 *   Colors     colour scheme of title bars and highlights, with a preview
 *   Terminal   the colours new Terminal windows use
 *   Mouse      touchpad, PS/2 mouse or both (from the next restart)
 *   Date & Time  date, time, time zone, and setting the clock from the
 *              internet (nettime) at start or now
 *
 * OK saves and closes, Apply saves and stays open, Cancel closes without
 * saving. The settings are files described in sxconf.h. After saving,
 * sxset tells the desktop (sxdesk) to read them again, and repaints the
 * window frames when the colour scheme changed.
 *
 *   sxset [desktop|colors|terminal|mouse|datetime]   opens at that page
 *
 * Keys: Left/Right change page, Up/Down change the choice on the page,
 * Enter is OK, Esc is Cancel.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <time.h>
#include "nano-X.h"
#include "sxconf.h"

#ifndef BINDIR
#define BINDIR		"/bin/"
#endif

#define C_BLACK		GR_RGB(0, 0, 0)
#define C_DKGRAY	GR_RGB(128, 128, 128)
#define C_FACE		GR_RGB(192, 192, 192)
#define C_WHITE		GR_RGB(255, 255, 255)

#define WIN_W		380
#define WIN_H		300
#define TAB_Y		6
#define TAB_H		20
#define PANEL_X		6
#define PANEL_Y		(TAB_Y + TAB_H)
#define PANEL_W		(WIN_W - 12)
#define PANEL_H		232
#define BTN_Y		(PANEL_Y + PANEL_H + 8)
#define BTN_W		75
#define BTN_H		23
#define ROW_H		14		/* list box line */

/* Desktop page: the screen picture, 1/5 size */
#define MON_SX		126
#define MON_SY		40
#define MON_SW		128
#define MON_SH		96
#define WALL_LX		16		/* wallpaper list */
#define WALL_LY		176
#define WALL_LW		150
#define SW_X		196		/* colour swatches */
#define SW_Y		176
#define SW_PITCH	20
#define AUTO_Y		222		/* "wallpaper's colour" check box */

/* Colors page */
#define TH_Y		160		/* scheme radio buttons */
#define TH_ROW		20
#define TH_COL2		196

enum { P_DESKTOP, P_COLORS, P_TERMINAL, P_MOUSE, P_DATETIME, NPAGES };
static const char *const page_names[NPAGES] = {
	"desktop", "colors", "terminal", "mouse", "datetime" };
static const char *const tab_labels[NPAGES] = {
	"Desktop", "Colors", "Terminal", "Mouse", "Date & Time" };

/*
 * Time zones. TZ in /bootopts is "<name><hours west>", e.g. EST5, CET-1.
 * ELKS's libc reads only the hours, so summer time is a check box that
 * picks the zone's summer name and one hour less, e.g. EDT4.
 */
struct zone {
	const char *std, *dst;		/* TZ names */
	signed char east;		/* hours east of UTC */
	const char *label;
};
static const struct zone zones[] = {
	{ "HST",  "HDT",  -10, "Hawaii" },
	{ "AKST", "AKDT",  -9, "Alaska" },
	{ "PST",  "PDT",   -8, "Pacific (Vancouver, Los Angeles)" },
	{ "MST",  "MDT",   -7, "Mountain (Calgary, Denver)" },
	{ "CST",  "CDT",   -6, "Central (Winnipeg, Chicago)" },
	{ "EST",  "EDT",   -5, "Eastern (Toronto, New York)" },
	{ "AST",  "ADT",   -4, "Atlantic (Halifax)" },
	{ "BRT",  "BRST",  -3, "Buenos Aires, Sao Paulo" },
	{ "UTC",  "BST",    0, "UTC, London" },
	{ "CET",  "CEST",   1, "Central Europe (Paris, Berlin)" },
	{ "EET",  "EEST",   2, "Eastern Europe (Athens, Kyiv)" },
	{ "MSK",  "MSD",    3, "Moscow, Istanbul" },
	{ "GST",  "GDT",    4, "Dubai" },
	{ "PKT",  "PKST",   5, "Pakistan" },
	{ "ICT",  "ICST",   7, "Bangkok, Jakarta" },
	{ "AWST", "AWDT",   8, "China, Singapore, Perth" },
	{ "JST",  "JDT",    9, "Japan, Korea" },
	{ "AEST", "AEDT",  10, "Sydney, Melbourne" },
	{ "NZST", "NZDT",  12, "New Zealand" },
};
#define NZONES		((int)(sizeof(zones) / sizeof(zones[0])))
#define ZONE_UTC	8

static const char *const mon_names[12] = {
	"January", "February", "March", "April", "May", "June", "July",
	"August", "September", "October", "November", "December" };

static const char *const looks[3] = { "white", "black", "green" };
static const char *const look_labels[3] = {
	"Black text on white", "White text on black", "Green text on black" };
static const GR_COLOR look_fg[3] = { GR_RGB(0, 0, 0), GR_RGB(255, 255, 255), GR_RGB(0, 255, 0) };
static const GR_COLOR look_bg[3] = { GR_RGB(255, 255, 255), GR_RGB(0, 0, 0), GR_RGB(0, 0, 0) };

static const char *const mice[3] = { "both", "touchpad", "ps2" };
static const char *const mouse_labels[3] = {
	"Touchpad and PS/2 mouse", "Touchpad only", "PS/2 mouse only" };

enum { B_OK, B_CANCEL, B_APPLY };
static const char *const btn_labels[3] = { "OK", "Cancel", "Apply" };

#define MAXWALLS	5
static char walls[MAXWALLS][12];	/* walls[0] is "none" */
static int nwalls;

/* the choices on screen, and as last saved */
struct choice {
	int wall, color, theme, look, mouse;
	int zone, dst, net;
};
static struct choice cur, saved;

/* the date and time on the Date & Time page; they follow the clock
 * until the user changes one */
static int dt_year, dt_mon, dt_day, dt_hour, dt_min;
static int dt_edited;
static char dt_status[48];

static GR_WINDOW_ID win;
static GR_GC_ID gc;
static int page;
static int btn_down = -1;		/* button held down */
static int scr_w = 640, scr_h = 480;

static const char radio_on[] =
	"....dddd...."
	"..ddkkkkdd.."
	".dwkwwwwkww."
	".dkwwwwwwlw."
	"dkwwwkkwwwlw"
	"dkwwkkkkwwlw"
	"dkwwkkkkwwlw"
	"dkwwwkkwwwlw"
	".dkwwwwwwlw."
	".dwlwwwwlww."
	"..wwllllww.."
	"....wwww....";

/* ---------- drawing helpers ---------- */

static void fill(GR_COLOR col, int x, int y, int w, int h)
{
	GrSetGCForeground(gc, col);
	GrFillRect(win, gc, x, y, w, h);
}

static void hline(GR_COLOR col, int x0, int x1, int y)
{
	GrSetGCForeground(gc, col);
	GrLine(win, gc, x0, y, x1, y);
}

static void vline(GR_COLOR col, int x, int y0, int y1)
{
	GrSetGCForeground(gc, col);
	GrLine(win, gc, x, y0, x, y1);
}

static void box3d(int x, int y, int w, int h, GR_COLOR tl, GR_COLOR br)
{
	hline(tl, x, x + w - 2, y);
	vline(tl, x, y, y + h - 2);
	hline(br, x, x + w - 1, y + h - 1);
	vline(br, x + w - 1, y, y + h - 1);
}

static void raised(int x, int y, int w, int h)
{
	box3d(x, y, w, h, C_FACE, C_BLACK);
	box3d(x + 1, y + 1, w - 2, h - 2, C_WHITE, C_DKGRAY);
}

static void sunken(int x, int y, int w, int h)
{
	box3d(x, y, w, h, C_DKGRAY, C_WHITE);
	box3d(x + 1, y + 1, w - 2, h - 2, C_BLACK, C_FACE);
}

static int text_width(const char *s)
{
	GR_SIZE w, h, b;

	GrGetGCTextSize(gc, (void *)s, -1, GR_TFASCII, &w, &h, &b);
	return w;
}

static void text(GR_COLOR col, int x, int y, const char *s)
{
	GrSetGCForeground(gc, col);
	GrText(win, gc, x, y, (void *)s, -1, GR_TFASCII | GR_TFTOP);
}

static int in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
	return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

/* 12x12 radio button, '.' transparent */
static void radio(int x, int y, int on)
{
	static const char keys[] = "dkwl";
	static const GR_COLOR cols[4] = {
		GR_RGB(128, 128, 128), GR_RGB(0, 0, 0),
		GR_RGB(255, 255, 255), GR_RGB(192, 192, 192) };
	GR_BITMAP bits[12];
	int c, i, px, py;

	for (c = 0; c < 4; c++) {
		memset(bits, 0, sizeof(bits));
		for (py = 0, i = 0; py < 12; py++)
			for (px = 0; px < 12; px++, i++) {
				char a = radio_on[i];
				/* the middle dot (black inside the white) only when on */
				if (!on && a == 'k' && py >= 4 && py <= 7 && px >= 4 && px <= 7)
					a = 'w';
				if (a == keys[c])
					bits[py] |= 0x8000 >> px;
			}
		GrSetGCForeground(gc, cols[c]);
		GrBitmap(win, gc, x, y, 12, 12, bits);
	}
}

/* a radio button and its label; returns the row's height */
static void radio_item(int x, int y, const char *label, int on)
{
	radio(x, y + 1, on);
	text(C_BLACK, x + 18, y, label);
}

/* 13x13 check box */
static void checkbox(int x, int y, int on)
{
	int k;

	sunken(x, y, 13, 13);
	fill(C_WHITE, x + 2, y + 2, 9, 9);
	if (on) {
		for (k = 0; k < 3; k++)
			vline(C_BLACK, x + 3 + k, y + 5 + k, y + 7 + k);
		for (k = 0; k < 4; k++)
			vline(C_BLACK, x + 6 + k, y + 6 - k, y + 8 - k);
	}
}

/* ---------- settings files ---------- */

static int word_index(const char *word, const char *const *list, int n)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcmp(word, list[i]))
			return i;
	return 0;
}

static void find_walls(void)
{
	DIR *d;
	struct dirent *e;
	int n;

	strcpy(walls[0], "none");
	nwalls = 1;
	d = opendir(WALL_DIR);
	if (!d)
		return;
	while ((e = readdir(d)) != NULL && nwalls < MAXWALLS) {
		n = strlen(e->d_name);
		if (n > 4 && n - 4 < (int)sizeof(walls[0]) &&
		    !strcmp(e->d_name + n - 4, ".sxw")) {
			char name[12];
			int k;
			memcpy(name, e->d_name, n - 4);
			name[n - 4] = '\0';
			/* keep them in alphabetical order */
			for (k = nwalls; k > 1 && strcmp(walls[k - 1], name) > 0; k--)
				strcpy(walls[k], walls[k - 1]);
			strcpy(walls[k], name);
			nwalls++;
		}
	}
	closedir(d);
}

/* which mouse /bootopts asks for, as setmouse writes it */
static int read_mouse(void)
{
	static char buf[1024];
	char *p;
	int fd = open("/bootopts", O_RDONLY), n, m = 0;

	if (fd < 0)
		return 0;
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n <= 0)
		return 0;
	buf[n] = '\0';
	for (p = buf; *p; ) {
		if (!strncmp(p, "MOUSE_PS2=none", 14))
			m = 1;
		else if (!strncmp(p, "MOUSE_TYPE=ps2", 14))
			m = 2;
		while (*p && *p != '\n')
			p++;
		if (*p)
			p++;
	}
	return m;
}

/* which zone the TZ= in /bootopts is; UTC when there is none */
static void load_zone(void)
{
	char tz[24], name[8];
	int i, n, k;

	cur.zone = ZONE_UTC;
	cur.dst = 0;
	load_tz(tz, sizeof(tz));
	if (!tz[0])
		return;
	{
		/* show times in it, whoever started us */
		static char env[28];
		snprintf(env, sizeof(env), "TZ=%s", tz);
		putenv(env);
		tzset();
	}
	for (k = 0; k < 7 && ((tz[k] >= 'A' && tz[k] <= 'Z') || (tz[k] >= 'a' && tz[k] <= 'z')); k++)
		name[k] = tz[k];
	name[k] = '\0';
	n = atoi(tz + k);
	for (i = 0; i < NZONES; i++) {
		if (!strcmp(name, zones[i].std) && n == -zones[i].east) {
			cur.zone = i;
			return;
		}
		if (!strcmp(name, zones[i].dst) && n == -zones[i].east - 1) {
			cur.zone = i;
			cur.dst = 1;
			return;
		}
	}
	for (i = 0; i < NZONES; i++)	/* a name we don't know: by the hours */
		if (n == -zones[i].east)
			cur.zone = i;
}

static void zone_tz(const struct choice *c, char *buf, int size)
{
	const struct zone *z = &zones[c->zone];

	if (c->dst)
		snprintf(buf, size, "%s%d", z->dst, -z->east - 1);
	else
		snprintf(buf, size, "%s%d", z->std, -z->east);
}

/* replace (or add) the TZ= line in /bootopts */
static int save_tz(const char *tz)
{
	static char in[1024], out[1100];
	char *p, *e;
	int fd, n, len = 0, done = 0;

	fd = open(BOOTOPTS, O_RDONLY);
	if (fd < 0)
		return -1;
	n = read(fd, in, sizeof(in) - 1);
	close(fd);
	if (n < 0)
		return -1;
	in[n] = '\0';
	for (p = in; *p; p = e) {
		e = strchr(p, '\n');
		e = e ? e + 1 : p + strlen(p);
		if (!done && (!strncmp(p, "TZ=", 3) || !strncmp(p, "#TZ=", 4))) {
			len += snprintf(out + len, sizeof(out) - len, "TZ=%s\n", tz);
			done = 1;
			continue;
		}
		if (!strncmp(p, "TZ=", 3))
			continue;		/* only one */
		memcpy(out + len, p, e - p);
		len += e - p;
	}
	if (!done)
		len += snprintf(out + len, sizeof(out) - len, "TZ=%s\n", tz);
	if (len > 1023)			/* the kernel reads at most 1023 bytes */
		return -1;
	fd = open(BOOTOPTS, O_WRONLY | O_TRUNC);
	if (fd < 0)
		return -1;
	write(fd, out, len);
	close(fd);
	sync();
	return 0;
}

static void set_tz_env(const struct choice *c)
{
	static char env[28];

	strcpy(env, "TZ=");
	zone_tz(c, env + 3, sizeof(env) - 3);
	putenv(env);
	tzset();
}

/* the date and time fields from the clock */
static void dt_from_clock(void)
{
	time_t now = time(NULL);
	struct tm *tm = localtime(&now);

	dt_year = tm->tm_year + 1900;
	dt_mon = tm->tm_mon;
	dt_day = tm->tm_mday;
	dt_hour = tm->tm_hour;
	dt_min = tm->tm_min;
}

static int days_in(int y, int m)
{
	static const char d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

	if (m == 1 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0))
		return 29;
	return d[m];
}

/*
 * set the system clock (and the hardware clock, in UTC). Only on ELKS:
 * a test build on a PC must not change the PC's clock.
 */
static int run_wait(const char *path, const char *a1, const char *a2);
static void set_system_time(long t)
{
#ifdef ELKS
	struct timeval tv;

	tv.tv_sec = t;
	tv.tv_usec = 0;
	if (settimeofday(&tv, NULL) == 0)
		run_wait("/bin/clock", "-w", "-u");
#else
	fprintf(stderr, "sxset: would set the clock to %ld\n", t);
#endif
}

/* days from 1970-01-01 to y-m-d, m 1-12 */
static long days_from_civil(int y, int m, int d)
{
	long era, yoe, doy, doe;

	y -= m <= 2;
	era = (y >= 0 ? y : y - 399) / 400;
	yoe = y - era * 400;
	doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097L + doe - 719468L;
}

/* run a program and wait for it; its output goes nowhere */
static int run_wait(const char *path, const char *a1, const char *a2)
{
	int pid = vfork(), st = -1;

	if (pid == 0) {
		int fd = open("/dev/null", O_WRONLY);
		if (fd >= 0) {
			dup2(fd, 1);
			dup2(fd, 2);
		}
		execl(path, path, a1, a2, (char *)NULL);
		_exit(127);
	}
	if (pid < 0)
		return -1;
	if (waitpid(pid, &st, 0) < 0)
		return -1;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* set the clock to the date and time fields, in the chosen zone */
static void set_clock(void)
{
	int east = zones[cur.zone].east + (cur.dst ? 1 : 0);

	set_system_time(days_from_civil(dt_year, dt_mon + 1, dt_day) * 86400L +
		dt_hour * 3600L + dt_min * 60L - east * 3600L);
}

static void load(void)
{
	char word[12];
	int i;

	find_walls();
	strcpy(word, "earth");
	load_word(WALL_FILE, word, sizeof(word));
	cur.wall = 0;
	for (i = 0; i < nwalls; i++)
		if (!strcmp(word, walls[i]))
			cur.wall = i;
	strcpy(word, "auto");
	load_word(COLOR_FILE, word, sizeof(word));
	cur.color = parse_color(word);
	strcpy(word, "standard");
	load_word(THEME_FILE, word, sizeof(word));
	cur.theme = find_theme(word);
	strcpy(word, "white");
	load_word(LOOK_FILE, word, sizeof(word));
	cur.look = word_index(word, looks, 3);
	cur.mouse = read_mouse();
	load_zone();
	strcpy(word, "on");
	load_word(NETTIME_FILE, word, sizeof(word));
	cur.net = strcmp(word, "off") != 0;
	saved = cur;
}

static int changed(void)
{
	return memcmp(&cur, &saved, sizeof(cur)) != 0 || dt_edited;
}

/* frames are drawn by the window manager: make it paint them again */
static void repaint_frames(void)
{
	GR_WINDOW_INFO ri, ci;
	GR_WINDOW_ID w;

	GrGetWindowInfo(GR_ROOT_WINDOW_ID, &ri);
	for (w = ri.child; w; w = ci.sibling) {
		GrGetWindowInfo(w, &ci);
		if (ci.mapped && ci.child)
			GrClearArea(w, 0, 0, 0, 0, GR_TRUE);
	}
}

static void apply(void)
{
	char num[8];
	char *pid;

	if (!dt_edited)
		dt_from_clock();	/* in the zone that was in use */

	if (cur.wall != saved.wall)
		save_word(WALL_FILE, walls[cur.wall]);
	if (cur.color != saved.color) {
		if (cur.color < 0)
			save_word(COLOR_FILE, "auto");
		else {
			snprintf(num, sizeof(num), "%d", cur.color);
			save_word(COLOR_FILE, num);
		}
	}
	if (cur.look != saved.look)
		save_word(LOOK_FILE, looks[cur.look]);
	if (cur.mouse != saved.mouse) {
		/* setmouse is a script: the kernel can't exec it, sh can */
		int pidm = vfork();
		if (pidm == 0) {
			int fd = open("/dev/null", O_WRONLY);
			if (fd >= 0) {
				dup2(fd, 1);
				dup2(fd, 2);
			}
			execl("/bin/sh", "sh", BINDIR "setmouse", mice[cur.mouse], (char *)NULL);
			_exit(1);
		}
		if (pidm > 0)
			waitpid(pidm, NULL, 0);
	}
	if (cur.theme != saved.theme) {
		save_word(THEME_FILE, themes[cur.theme].name);
		set_theme_colors(cur.theme);
		repaint_frames();
	}
	if (cur.net != saved.net)
		save_word(NETTIME_FILE, cur.net ? "on" : "off");
	if (cur.zone != saved.zone || cur.dst != saved.dst) {
		char tz[16];
		zone_tz(&cur, tz, sizeof(tz));
		save_tz(tz);
		set_tz_env(&cur);
	}
	/*
	 * A new time, or a new zone: the clock is set so that the time shown
	 * (which the user sees and may have changed) is right in the zone.
	 */
	if (dt_edited)
		set_clock();
	else if (cur.zone != saved.zone || cur.dst != saved.dst) {
		/* same time on the clock face: move UTC by the zone change */
		int old_east = zones[saved.zone].east + saved.dst;
		int new_east = zones[cur.zone].east + cur.dst;
		set_system_time(time(NULL) + (old_east - new_east) * 3600L);
	}
	dt_edited = 0;
	/* the desktop reads the files again */
	pid = getenv(PID_ENV);
	if (pid && atoi(pid) > 1)
		kill(atoi(pid), SIGUSR1);
	saved = cur;
}

/* ---------- Desktop page ---------- */

/* a wallpaper's header: size, background colour, flags; 0 if none */
static int wall_header(int i, int *w, int *h, int *bg, int *flags)
{
	char path[40];
	unsigned char hdr[10];
	int fd, ok = 0;

	*bg = 3;			/* teal, as the desktop uses */
	*flags = 0;
	if (i <= 0)
		return -1;
	snprintf(path, sizeof(path), WALL_DIR "%s.sxw", walls[i]);
	fd = open(path, O_RDONLY);
	if (fd < 0)
		return -1;
	if (read(fd, hdr, 10) == 10 && !memcmp(hdr, "SXW1", 4)) {
		*w = hdr[4] | (hdr[5] << 8);
		*h = hdr[6] | (hdr[7] << 8);
		*bg = hdr[8] & 15;
		*flags = hdr[9];
		ok = 1;
	}
	if (!ok) {
		close(fd);
		return -1;
	}
	return fd;
}

/* the desktop colour number a choice gives */
static int desk_color_num(const struct choice *c)
{
	int w, h, bg, flags, fd;

	if (c->color >= 0)
		return c->color;
	fd = wall_header(c->wall, &w, &h, &bg, &flags);
	if (fd >= 0)
		close(fd);
	return bg;
}

static GR_COLOR desk_color_of(const struct choice *c)
{
	return ega_cols[desk_color_num(c)];
}

/*
 * the wallpaper at 1/5 size: every 5th pixel of every 5th row (of a
 * wallpaper drawn 2x2, every 5th half pixel)
 */
#define PIC_WORDS	(MON_SW / 16)
static void draw_screen_picture(void)
{
	static unsigned char row[160];
	static GR_BITMAP bits[16][8 * PIC_WORDS];
	int w, h, bg, flags, fd, sc;
	int scale = scr_w / MON_SW;
	int pw, ph, px0, py0, rb, y, n, r, x, c;
	unsigned int seen;

	if (scale < 1)
		scale = 1;
	fill(desk_color_of(&cur), MON_SX, MON_SY, MON_SW, MON_SH);
	fd = wall_header(cur.wall, &w, &h, &bg, &flags);
	if (fd >= 0) {
		/* stars, as sxdesk draws them, when the background is the wallpaper's */
		if ((flags & 1) && (cur.color < 0 || cur.color == bg)) {
			unsigned int rr = 12345;
			int i, sx, sy;
			for (i = 0; i < 90; i++) {
				rr = rr * 25173U + 13849U;
				sx = (rr >> 4) % scr_w;
				rr = rr * 25173U + 13849U;
				sy = (rr >> 4) % (scr_h - 28);
				GrSetGCForeground(gc, (i & 3) ? C_DKGRAY : C_WHITE);
				GrPoint(win, gc, MON_SX + sx / scale, MON_SY + sy / scale);
			}
		}
		sc = (flags & 2) ? 2 : 1;
		pw = w * sc / scale;
		ph = h * sc / scale;
		rb = (w + 1) / 2;
		px0 = MON_SX + (scr_w - w * sc) / 2 / scale;
		py0 = MON_SY + (scr_h - 28 - h * sc) / 2 / scale;
		if (pw > MON_SW)
			pw = MON_SW;
		if (rb > (int)sizeof(row))
			ph = 0;
		for (y = 0; y < ph; y += n) {
			n = ph - y < 8 ? ph - y : 8;
			seen = 0;
			for (r = 0; r < n; r++) {
				lseek(fd, 10L + (long)((y + r) * scale / sc) * rb, SEEK_SET);
				if (read(fd, row, rb) != rb)
					break;
				for (x = 0; x < pw; x++) {
					int sx = x * scale / sc;
					int v = (sx & 1) ? (row[sx >> 1] & 15) : (row[sx >> 1] >> 4);
					if (!(seen & (1U << v))) {
						seen |= 1U << v;
						memset(bits[v], 0, sizeof(bits[0]));
					}
					bits[v][r * PIC_WORDS + (x >> 4)] |= 0x8000 >> (x & 15);
				}
			}
			seen &= ~(1U << bg);	/* the desktop colour shows there */
			for (c = 0; c < 16; c++) {
				if (!(seen & (1U << c)))
					continue;
				GrSetGCForeground(gc, ega_cols[c]);
				GrBitmap(win, gc, px0, py0 + y, MON_SW, n, bits[c]);
			}
		}
		close(fd);
	}
	/* the taskbar and its Start button */
	fill(C_FACE, MON_SX, MON_SY + MON_SH - 6, MON_SW, 6);
	hline(C_WHITE, MON_SX, MON_SX + MON_SW - 1, MON_SY + MON_SH - 6);
	fill(C_DKGRAY, MON_SX + 1, MON_SY + MON_SH - 4, 11, 3);
}

static void draw_monitor(void)
{
	/* case, screen, stand */
	raised(MON_SX - 10, MON_SY - 8, MON_SW + 20, MON_SH + 18);
	sunken(MON_SX - 2, MON_SY - 2, MON_SW + 4, MON_SH + 4);
	fill(C_FACE, MON_SX + MON_SW / 2 - 20, MON_SY + MON_SH + 10, 40, 4);
	raised(MON_SX + MON_SW / 2 - 34, MON_SY + MON_SH + 14, 68, 6);
	draw_screen_picture();
}

static void draw_wall_list(void)
{
	int i, y;
	char label[12];
	GR_COLOR hl = themes[saved.theme].active;

	sunken(WALL_LX, WALL_LY, WALL_LW, MAXWALLS * ROW_H + 4);
	fill(C_WHITE, WALL_LX + 2, WALL_LY + 2, WALL_LW - 4, MAXWALLS * ROW_H);
	for (i = 0; i < nwalls; i++) {
		y = WALL_LY + 2 + i * ROW_H;
		strcpy(label, i ? walls[i] : "(None)");
		if (label[0] >= 'a' && label[0] <= 'z')
			label[0] -= 'a' - 'A';
		if (i == cur.wall)
			fill(hl, WALL_LX + 2, y, WALL_LW - 4, ROW_H);
		text(i == cur.wall ? C_WHITE : C_BLACK, WALL_LX + 5, y, label);
	}
}

static void draw_swatches(void)
{
	int c, x, y;

	for (c = 0; c < 16; c++) {
		x = SW_X + (c & 7) * SW_PITCH;
		y = SW_Y + (c >> 3) * SW_PITCH;
		/* the chosen one has a black frame round it */
		box3d(x - 2, y - 2, 20, 20, c == cur.color ? C_BLACK : C_FACE,
			c == cur.color ? C_BLACK : C_FACE);
		sunken(x, y, 16, 16);
		fill(ega_cols[c], x + 2, y + 2, 12, 12);
	}
	checkbox(SW_X, AUTO_Y, cur.color < 0);
	text(C_BLACK, SW_X + 19, AUTO_Y, "Wallpaper's own colour");
}

static void draw_desktop_page(void)
{
	draw_monitor();
	text(C_BLACK, WALL_LX, WALL_LY - 16, "Wallpaper:");
	draw_wall_list();
	text(C_BLACK, SW_X - 2, SW_Y - 16, "Background colour:");
	draw_swatches();
}

/* ---------- Colors page ---------- */

static void mini_window(int x, int y, int w, int h, GR_COLOR cap, GR_COLOR capt,
	const char *title)
{
	raised(x, y, w, h);
	fill(C_FACE, x + 2, y + 2, w - 4, h - 4);
	fill(cap, x + 3, y + 3, w - 6, 16);
	text(capt, x + 6, y + 4, title);
	text(capt, x + 7, y + 4, title);
}

#define PV_Y		(PANEL_Y + 10)	/* the preview */
#define PV_H		100

static void draw_colors_preview(void)
{
	const struct theme *t = &themes[cur.theme];

	sunken(16, PV_Y, PANEL_W - 20, PV_H);
	fill(desk_color_of(&saved), 18, PV_Y + 2, PANEL_W - 24, PV_H - 4);
	mini_window(30, PV_Y + 8, 200, 56, t->inactive, C_FACE, "Inactive window");
	mini_window(110, PV_Y + 30, 230, 64, t->active, C_WHITE, "Active window");
	sunken(116, PV_Y + 50, 218, 40);
	fill(C_WHITE, 118, PV_Y + 52, 214, 36);
	text(C_BLACK, 122, PV_Y + 54, "Normal text");
	fill(t->active, 118, PV_Y + 70, 214, 15);
	text(C_WHITE, 122, PV_Y + 71, "Selected item");
}

static void draw_theme_list(void)
{
	int i, x, y;

	fill(C_FACE, 16, TH_Y - 2, PANEL_W - 20, 4 * TH_ROW);
	for (i = 0; i < NTHEMES; i++) {
		x = i < 4 ? 24 : TH_COL2;
		y = TH_Y + (i < 4 ? i : i - 4) * TH_ROW;
		/* a chip of the scheme's colour, then its name */
		radio(x, y + 1, i == cur.theme);
		sunken(x + 18, y, 14, 14);
		fill(themes[i].active, x + 20, y + 2, 10, 10);
		text(C_BLACK, x + 38, y, themes[i].label);
	}
}

static void draw_colors_page(void)
{
	draw_colors_preview();
	text(C_BLACK, 16, TH_Y - 19, "Colour scheme:");
	draw_theme_list();
}

/* ---------- Terminal and Mouse pages ---------- */

#define LOOK_Y		(PANEL_Y + 20)
#define LOOK_ROW	50

static void draw_terminal_page(void)
{
	int i, y;

	for (i = 0; i < 3; i++) {
		y = LOOK_Y + i * LOOK_ROW;
		radio_item(24, y + 10, look_labels[i], i == cur.look);
		sunken(210, y, 140, 36);
		fill(look_bg[i], 212, y + 2, 136, 32);
		text(look_fg[i], 216, y + 4, "# ls /bin");
		text(look_fg[i], 216, y + 18, "cat  cp  date  ls");
	}
	text(C_BLACK, 24, PANEL_Y + PANEL_H - 50, "Terminal windows opened from now on");
	text(C_BLACK, 24, PANEL_Y + PANEL_H - 34, "use the colours you pick.");
}

#define MOUSE_Y		(PANEL_Y + 24)
#define MOUSE_ROW	26

static void draw_mouse_page(void)
{
	int i;

	text(C_BLACK, 24, MOUSE_Y, "Use for pointing:");
	for (i = 0; i < 3; i++)
		radio_item(32, MOUSE_Y + 26 + i * MOUSE_ROW, mouse_labels[i], i == cur.mouse);
	text(C_BLACK, 24, MOUSE_Y + 120, "The mouse setting is used from the next");
	text(C_BLACK, 24, MOUSE_Y + 136, "restart (Start > Shut Down... > Restart).");
	text(C_BLACK, 24, MOUSE_Y + 160, "\"Touchpad only\" frees the PS/2 port.");
}

/* ---------- Date & Time page ---------- */

static void draw_page(void);
static void draw_button(int b);

#define DT_Y0		(PANEL_Y + 16)
#define SPIN_H		20
#define NSPINS		7
enum { S_MON, S_DAY, S_YEAR, S_HOUR, S_MIN, S_AMPM, S_ZONE };
static const short spin_x[NSPINS] = { 70, 180, 226, 70, 124, 174, 20 };
static const short spin_y[NSPINS] = { 0, 0, 0, 30, 30, 30, 84 };
static const short spin_w[NSPINS] = { 104, 40, 60, 46, 46, 50, 330 };
#define DST_Y		(DT_Y0 + 112)
#define NET_Y		(DT_Y0 + 150)
#define NOW_X		268
#define NOW_W		80

static void small_arrow(int x, int y, int up)
{
	int k;

	raised(x, y, 14, 9);
	for (k = 0; k < 3; k++)
		hline(C_BLACK, x + 4 + k, x + 9 - k, up ? y + 6 - k : y + 2 + k);
}

static void spinner(int i, const char *s)
{
	int x = spin_x[i], y = DT_Y0 + spin_y[i], w = spin_w[i];

	sunken(x, y, w, SPIN_H);
	fill(C_WHITE, x + 2, y + 2, w - 4, SPIN_H - 4);
	text(C_BLACK, x + 5, y + 3, s);
	small_arrow(x + w - 16, y + 1, 1);
	small_arrow(x + w - 16, y + 10, 0);
}

static void draw_datetime_page(void)
{
	char buf[48];
	const struct zone *z = &zones[cur.zone];
	int east = z->east;

	if (!dt_edited)
		dt_from_clock();
	text(C_BLACK, 20, DT_Y0 + 3, "Date:");
	spinner(S_MON, mon_names[dt_mon]);
	snprintf(buf, sizeof(buf), "%d", dt_day);
	spinner(S_DAY, buf);
	snprintf(buf, sizeof(buf), "%d", dt_year);
	spinner(S_YEAR, buf);

	text(C_BLACK, 20, DT_Y0 + 33, "Time:");
	snprintf(buf, sizeof(buf), "%d", dt_hour % 12 ? dt_hour % 12 : 12);
	spinner(S_HOUR, buf);
	text(C_BLACK, 118, DT_Y0 + 33, ":");
	snprintf(buf, sizeof(buf), "%02d", dt_min);
	spinner(S_MIN, buf);
	spinner(S_AMPM, dt_hour < 12 ? "AM" : "PM");

	text(C_BLACK, 20, DT_Y0 + 66, "Time zone:");
	snprintf(buf, sizeof(buf), "(UTC%c%02d:00) %s", east < 0 ? '-' : '+',
		east < 0 ? -east : east, z->label);
	spinner(S_ZONE, buf);
	checkbox(20, DST_Y, cur.dst);
	text(C_BLACK, 39, DST_Y, "Summer time (clock one hour ahead)");

	hline(C_DKGRAY, 16, PANEL_X + PANEL_W - 12, NET_Y - 12);
	hline(C_WHITE, 16, PANEL_X + PANEL_W - 12, NET_Y - 11);
	checkbox(20, NET_Y, cur.net);
	text(C_BLACK, 39, NET_Y, "Set the clock from the internet");
	text(C_BLACK, 39, NET_Y + 15, "when the desktop starts");
	raised(NOW_X, NET_Y - 2, NOW_W, 23);
	text(C_BLACK, NOW_X + (NOW_W - text_width("Set now")) / 2, NET_Y + 3, "Set now");
	text(C_BLACK, 20, NET_Y + 40, dt_status);
}

static void spin(int i, int dir)
{
	switch (i) {
	case S_MON:	dt_mon = (dt_mon + dir + 12) % 12; break;
	case S_DAY:
		dt_day += dir;
		if (dt_day < 1)
			dt_day = days_in(dt_year, dt_mon);
		else if (dt_day > days_in(dt_year, dt_mon))
			dt_day = 1;
		break;
	case S_YEAR:
		dt_year += dir;
		if (dt_year < 2000)
			dt_year = 2099;
		else if (dt_year > 2099)
			dt_year = 2000;
		break;
	case S_HOUR:	dt_hour = (dt_hour + dir + 24) % 24; break;
	case S_MIN:	dt_min = (dt_min + dir + 60) % 60; break;
	case S_AMPM:	dt_hour = (dt_hour + 12) % 24; break;
	case S_ZONE:
		if (cur.zone + dir >= 0 && cur.zone + dir < NZONES)
			cur.zone += dir;
		return;
	}
	if (dt_day > days_in(dt_year, dt_mon))
		dt_day = days_in(dt_year, dt_mon);
	dt_edited = 1;
}

static void set_now(void)
{
	int r;

	strcpy(dt_status, "Asking the internet for the time...");
	fill(C_FACE, 16, NET_Y + 38, PANEL_W - 20, 16);
	text(C_BLACK, 20, NET_Y + 40, dt_status);
	GrFlush();
	r = run_wait(BINDIR "nettime", "-q", NULL);
	if (r == 0) {
		strcpy(dt_status, "The clock was set from the internet.");
		dt_edited = 0;
	} else if (r == 1)
		strcpy(dt_status, "No answer. Is the network connected?");
	else
		snprintf(dt_status, sizeof(dt_status), "The time could not be set (%d).", r);
	draw_page();
	draw_button(B_APPLY);
}

/* a click on the Date & Time page: 1 if a choice changed */
static int datetime_click(int x, int y)
{
	int i, sx, sy;

	for (i = 0; i < NSPINS; i++) {
		sx = spin_x[i] + spin_w[i] - 16;
		sy = DT_Y0 + spin_y[i];
		if (in_rect(x, y, sx, sy, 16, SPIN_H)) {
			spin(i, y < sy + SPIN_H / 2 ? 1 : -1);
			return 1;
		}
	}
	if (in_rect(x, y, 16, DST_Y - 2, 260, 17)) {
		cur.dst = !cur.dst;
		return 1;
	}
	if (in_rect(x, y, NOW_X, NET_Y - 2, NOW_W, 23)) {
		set_now();
		return 0;
	}
	if (in_rect(x, y, 16, NET_Y - 2, 240, 32)) {
		cur.net = !cur.net;
		return 1;
	}
	return 0;
}

/* ---------- frame: tabs, panel, buttons ---------- */

static int tab_x(int i, int *w)
{
	int x = PANEL_X + 2, k;

	for (k = 0; k < i; k++)
		x += text_width(tab_labels[k]) + 16;
	*w = text_width(tab_labels[i]) + 16;
	return x;
}

static void draw_tabs(void)
{
	int i, x, w;

	fill(C_FACE, 0, 0, WIN_W, PANEL_Y);
	for (i = 0; i < NPAGES; i++) {
		x = tab_x(i, &w);
		if (i == page)
			continue;
		hline(C_WHITE, x + 2, x + w - 3, TAB_Y + 2);
		vline(C_WHITE, x, TAB_Y + 4, PANEL_Y - 1);
		GrPoint(win, gc, x + 1, TAB_Y + 3);
		vline(C_DKGRAY, x + w - 2, TAB_Y + 3, PANEL_Y - 1);
		vline(C_BLACK, x + w - 1, TAB_Y + 4, PANEL_Y - 1);
		text(C_BLACK, x + 8, TAB_Y + 5, tab_labels[i]);
	}
}

static void draw_panel(void)
{
	int x, w;

	raised(PANEL_X, PANEL_Y, PANEL_W, PANEL_H);
	/* the chosen tab, a little bigger, joined to the panel */
	x = tab_x(page, &w) - 2;
	w += 4;
	hline(C_WHITE, x + 2, x + w - 3, TAB_Y);
	vline(C_WHITE, x, TAB_Y + 2, PANEL_Y);
	GrPoint(win, gc, x + 1, TAB_Y + 1);
	vline(C_DKGRAY, x + w - 2, TAB_Y + 1, PANEL_Y);
	vline(C_BLACK, x + w - 1, TAB_Y + 2, PANEL_Y - 1);
	fill(C_FACE, x + 1, TAB_Y + 1, w - 3, TAB_H + 1);
	text(C_BLACK, x + 10, TAB_Y + 3, tab_labels[page]);
	text(C_BLACK, x + 11, TAB_Y + 3, tab_labels[page]);
}

static int btn_x(int b)
{
	return WIN_W - 6 - (3 - b) * (BTN_W + 6);
}

static void draw_button(int b)
{
	int x = btn_x(b), down = (b == btn_down);
	int grey = (b == B_APPLY && !changed());
	const char *s = btn_labels[b];
	int tx = x + (BTN_W - text_width(s)) / 2 + down;
	int ty = BTN_Y + 5 + down;

	fill(C_FACE, x, BTN_Y, BTN_W, BTN_H);
	if (down) {
		box3d(x, BTN_Y, BTN_W, BTN_H, C_BLACK, C_BLACK);
		box3d(x + 1, BTN_Y + 1, BTN_W - 2, BTN_H - 2, C_DKGRAY, C_DKGRAY);
	} else if (b == B_OK) {		/* the default button has a black rim */
		box3d(x, BTN_Y, BTN_W, BTN_H, C_BLACK, C_BLACK);
		raised(x + 1, BTN_Y + 1, BTN_W - 2, BTN_H - 2);
	} else
		raised(x, BTN_Y, BTN_W, BTN_H);
	if (grey) {
		text(C_WHITE, tx + 1, ty + 1, s);
		text(C_DKGRAY, tx, ty, s);
	} else
		text(C_BLACK, tx, ty, s);
}

static void draw_page(void)
{
	fill(C_FACE, PANEL_X + 2, PANEL_Y + 2, PANEL_W - 4, PANEL_H - 4);
	switch (page) {
	case P_DESKTOP:		draw_desktop_page(); break;
	case P_COLORS:		draw_colors_page(); break;
	case P_TERMINAL:	draw_terminal_page(); break;
	case P_MOUSE:		draw_mouse_page(); break;
	case P_DATETIME:	draw_datetime_page(); break;
	}
}

static void draw_all(void)
{
	int b;

	draw_tabs();
	draw_panel();
	draw_page();
	fill(C_FACE, 0, PANEL_Y + PANEL_H, WIN_W, WIN_H - PANEL_Y - PANEL_H);
	for (b = 0; b < 3; b++)
		draw_button(b);
}

static void set_page(int p)
{
	if (p < 0 || p >= NPAGES || p == page)
		return;
	page = p;
	draw_tabs();
	draw_panel();
	draw_page();
}

/* something on the page changed: redraw what shows it */
static void choice_changed(void)
{
	draw_page();
	draw_button(B_APPLY);
}

/* ---------- input ---------- */

static void page_click(int x, int y)
{
	int i;
	struct choice old = cur;

	switch (page) {
	case P_DESKTOP:
		if (in_rect(x, y, WALL_LX, WALL_LY + 2, WALL_LW, nwalls * ROW_H))
			cur.wall = (y - WALL_LY - 2) / ROW_H;
		for (i = 0; i < 16; i++)
			if (in_rect(x, y, SW_X + (i & 7) * SW_PITCH - 2,
			    SW_Y + (i >> 3) * SW_PITCH - 2, SW_PITCH, SW_PITCH))
				cur.color = i;
		if (in_rect(x, y, SW_X, AUTO_Y - 2, 180, 17))
			cur.color = cur.color < 0 ? desk_color_num(&cur) : -1;
		break;
	case P_COLORS:
		for (i = 0; i < NTHEMES; i++) {
			int tx = i < 4 ? 24 : TH_COL2;
			int ty = TH_Y + (i < 4 ? i : i - 4) * TH_ROW;
			if (in_rect(x, y, tx, ty - 2, 165, TH_ROW))
				cur.theme = i;
		}
		break;
	case P_TERMINAL:
		for (i = 0; i < 3; i++)
			if (in_rect(x, y, 16, LOOK_Y + i * LOOK_ROW, PANEL_W - 20, 40))
				cur.look = i;
		break;
	case P_MOUSE:
		for (i = 0; i < 3; i++)
			if (in_rect(x, y, 28, MOUSE_Y + 24 + i * MOUSE_ROW, 240, MOUSE_ROW - 4))
				cur.mouse = i;
		break;
	case P_DATETIME:
		if (datetime_click(x, y))
			choice_changed();
		return;
	}
	if (memcmp(&old, &cur, sizeof(cur)))
		choice_changed();
}

/*
 * Up/Down move the page's choice. "dir" is -1 or 1.
 */
static void page_key(int dir)
{
	int *v = NULL, n = 0;

	switch (page) {
	case P_DESKTOP:	v = &cur.wall;	n = nwalls;	break;
	case P_COLORS:	v = &cur.theme;	n = NTHEMES;	break;
	case P_TERMINAL: v = &cur.look;	n = 3;		break;
	case P_MOUSE:	v = &cur.mouse;	n = 3;		break;
	case P_DATETIME: v = &cur.zone;	n = NZONES;	break;
	}
	if (*v + dir < 0 || *v + dir >= n)
		return;
	*v += dir;
	choice_changed();
}

static void button_action(int b)
{
	if (b == B_APPLY && !changed())
		return;
	if (b != B_CANCEL && changed())
		apply();
	if (b == B_APPLY) {
		draw_button(B_APPLY);
		if (page == P_DESKTOP || page == P_COLORS)
			draw_page();	/* highlight colour, saved desktop */
		return;
	}
	GrClose();
	exit(0);
}

static void button_down(int x, int y)
{
	int b, w;

	for (b = 0; b < NPAGES; b++) {
		/*
		 * tab_x() first, on its own: the order a call's arguments
		 * are worked out in is not fixed, and the ELKS compiler read
		 * w before tab_x() had set it, so the tab clicks went wrong.
		 */
		int tx = tab_x(b, &w);

		if (in_rect(x, y, tx, TAB_Y, w, TAB_H)) {
			set_page(b);
			return;
		}
	}
	for (b = 0; b < 3; b++)
		if (in_rect(x, y, btn_x(b), BTN_Y, BTN_W, BTN_H)) {
			if (b == B_APPLY && !changed())
				return;
			btn_down = b;
			draw_button(b);
			return;
		}
	if (in_rect(x, y, PANEL_X, PANEL_Y, PANEL_W, PANEL_H))
		page_click(x, y);
}

static void button_up(int x, int y)
{
	int b = btn_down;

	if (b < 0)
		return;
	btn_down = -1;
	draw_button(b);
	if (in_rect(x, y, btn_x(b), BTN_Y, BTN_W, BTN_H))
		button_action(b);
}

/* another Settings window open already? bring it to the front instead */
static int raise_other(void)
{
	GR_WINDOW_INFO ri, ci;
	GR_WM_PROPERTIES props;
	GR_WINDOW_ID w;
	int found = 0;

	GrGetWindowInfo(GR_ROOT_WINDOW_ID, &ri);
	for (w = ri.child; w && !found; w = ci.sibling) {
		GrGetWindowInfo(w, &ci);
		if (!ci.child)
			continue;
		GrGetWMProperties(ci.child, &props);
		if (props.title) {
			if (!strcmp((char *)props.title, "Settings")) {
				GrMapWindow(w);
				GrRaiseWindow(w);
				GrSetFocus(ci.child);
				found = 1;
			}
			free(props.title);
		}
	}
	return found;
}

int main(int argc, char **argv)
{
	GR_SCREEN_INFO si;
	GR_EVENT ev;
	int i, dirty = 0;

	if (GrOpen() < 0) {
		fprintf(stderr, "sxset: cannot open Nano-X\n");
		return 1;
	}
	if (raise_other()) {
		GrClose();
		return 0;
	}
	if (argc > 1)
		for (i = 0; i < NPAGES; i++)
			if (!strcmp(argv[1], page_names[i]))
				page = i;
	GrGetScreenInfo(&si);
	scr_w = si.cols;
	scr_h = si.rows;
	load();

	gc = GrNewGC();
	GrSetGCUseBackground(gc, GR_FALSE);
	win = GrNewWindowEx(GR_WM_PROPS_APPWINDOW | GR_WM_PROPS_NORESIZE, "Settings",
		GR_ROOT_WINDOW_ID, (scr_w - WIN_W) / 2, (scr_h - 28 - WIN_H) / 2 - 10,
		WIN_W, WIN_H, C_FACE);
	GrSelectEvents(win, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN |
		GR_EVENT_MASK_BUTTON_UP | GR_EVENT_MASK_KEY_DOWN | GR_EVENT_MASK_CLOSE_REQ);
	GrMapWindow(win);
	GrSetFocus(win);

	for (;;) {
		/* exposures come in pieces: paint once they have all arrived */
		if (dirty)
			GrGetNextEventTimeout(&ev, 20L);
		else if (page == P_DATETIME && !dt_edited)
			GrGetNextEventTimeout(&ev, 1000L);	/* the clock moves */
		else
			GrGetNextEvent(&ev);
		switch (ev.type) {
		case GR_EVENT_TYPE_TIMEOUT:
			if (dirty)
				draw_all();
			else if (page == P_DATETIME && !dt_edited) {
				int m = dt_min;
				dt_from_clock();
				if (m != dt_min)
					draw_page();
			}
			dirty = 0;
			break;
		case GR_EVENT_TYPE_EXPOSURE:
			dirty = 1;
			break;
		case GR_EVENT_TYPE_BUTTON_DOWN:
			GrSetFocus(win);
			button_down(ev.button.x, ev.button.y);
			break;
		case GR_EVENT_TYPE_BUTTON_UP:
			button_up(ev.button.x, ev.button.y);
			break;
		case GR_EVENT_TYPE_KEY_DOWN:
			switch (ev.keystroke.ch) {
			case MWKEY_LEFT:	set_page(page - 1); break;
			case MWKEY_RIGHT:	set_page(page + 1); break;
			case MWKEY_UP:		page_key(-1); break;
			case MWKEY_DOWN:	page_key(1); break;
			case '\r':
			case '\n':		button_action(B_OK); break;
			case MWKEY_ESCAPE:	button_action(B_CANCEL); break;
			}
			break;
		case GR_EVENT_TYPE_CLOSE_REQ:
			GrClose();
			return 0;
		}
	}
}
