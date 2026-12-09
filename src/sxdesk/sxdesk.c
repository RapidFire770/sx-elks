/*
 * sxdesk - the SX-ELKS desktop for Nano-X.
 *
 * A Windows 95 style shell: teal desktop with icons (double-click to
 * open), a taskbar with a Start button, a clock and free memory, a Start
 * menu with a Programs and a Settings submenu, and a Shut Down dialog.
 *
 * Based on the ideas in nxdsktop by Anton Andreev (Microwindows demos),
 * which stays on the card as a fallback.
 *
 * Windows (all children of the root, none decorated by the WM except
 * the Shut Down dialog):
 *   desk   the desktop and its icons, kept at the bottom
 *   bar    the taskbar, raised whenever another window is mapped
 *   menu   the Start menu, made when opened, destroyed when closed
 *   sub    a submenu of the Start menu
 *   dlg    the Shut Down dialog
 *
 * Keys: with the Start menu open, Up/Down/Left/Right, Enter and Esc
 * work. In the Shut Down dialog, Up/Down pick, Enter is Yes, Esc is No.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/select.h>
#include "nano-X.h"
#ifdef ELKS
#include <sys/ioctl.h>
#include <linuxmt/mem.h>
#endif

#include "icons.h"

#ifndef BINDIR
#define BINDIR		"/bin/"		/* where the programs are */
#endif

/* the 16 EGA colours used (the VGA driver shows exactly these) */
#define C_BLACK		GR_RGB(0, 0, 0)
#define C_NAVY		GR_RGB(0, 0, 128)
#define C_TEAL		GR_RGB(0, 128, 128)
#define C_DKGRAY	GR_RGB(128, 128, 128)
#define C_FACE		GR_RGB(192, 192, 192)
#define C_WHITE		GR_RGB(255, 255, 255)

/* taskbar */
#define BAR_H		28
#define START_X		2
#define START_Y		4
#define START_W		56
#define START_H		22

/* desktop icons */
#define CELL_W		76
#define CELL_H		68
#define ICON_TOP	10

/* menus */
#define BANNER_W	21
#define TOP_ITEM_H	26
#define SUB_ITEM_H	20
#define SEP_H		8

/* double-click time, ms */
#define DCLICK_MS	600L

/* ---------- actions ---------- */

enum { A_SEP, A_SUB, A_RUN, A_IMAGE, A_HELP, A_SHUTDOWN, A_MOUSE };

struct mitem {
	const char *label;
	const char *icon;	/* 16x16 art, or NULL */
	char act;
	char sub;		/* submenu number for A_SUB */
	const char *arg;	/* program, or setmouse argument */
};

static const struct mitem programs_menu[] = {
	{ "Terminal",     ic_terminal16, A_RUN,   0, "nxterm" },
	{ "Text Editor",  ic_editor16,   A_RUN,   0, "nxedit" },
	{ "Calculator",   ic_calc16,     A_RUN,   0, "nxcalc" },
	{ "Clock",        ic_clock16,    A_RUN,   0, "nxclock" },
	{ "Image Viewer", ic_image16,    A_IMAGE, 0, NULL },
	{ "World Map",    ic_world16,    A_RUN,   0, "nxworld" },
	{ NULL,           NULL,          A_SEP,   0, NULL },
	{ "Minesweeper",  ic_mine16,     A_RUN,   0, "nxmine" },
	{ "Tetris",       ic_tetris16,   A_RUN,   0, "nxtetris" },
};

static const struct mitem settings_menu[] = {
	{ "Mouse: Touchpad + PS/2", ic_mouse16, A_MOUSE, 0, "both" },
	{ "Mouse: Touchpad only",   ic_mouse16, A_MOUSE, 0, "touchpad" },
	{ "Mouse: PS/2 only",       ic_mouse16, A_MOUSE, 0, "ps2" },
};

static const struct mitem start_menu[] = {
	{ "Programs",      ic_programs16, A_SUB,      0, NULL },
	{ "Settings",      ic_settings16, A_SUB,      1, NULL },
	{ "Help",          ic_help16,     A_HELP,     0, NULL },
	{ NULL,            NULL,          A_SEP,      0, NULL },
	{ "Shut Down...",  ic_shutdown16, A_SHUTDOWN, 0, NULL },
};

#define NITEMS(a)	((int)(sizeof(a) / sizeof((a)[0])))

static const struct {
	const struct mitem *items;
	int n;
} submenus[] = {
	{ programs_menu, NITEMS(programs_menu) },
	{ settings_menu, NITEMS(settings_menu) },
};

struct dicon {
	const char *label;
	const char *icon;	/* 32x32 art */
	char act;
	const char *arg;
};

static const struct dicon desk_icons[] = {
	{ "Terminal",     ic_terminal32, A_RUN,   "nxterm" },
	{ "Text Editor",  ic_editor32,   A_RUN,   "nxedit" },
	{ "Calculator",   ic_calc32,     A_RUN,   "nxcalc" },
	{ "Image Viewer", ic_image32,    A_IMAGE, NULL },
	{ "Minesweeper",  ic_mine32,     A_RUN,   "nxmine" },
};
#define NDICONS		NITEMS(desk_icons)

static const char help_text[] =
	"SX-ELKS desktop\n"
	"\n"
	"Double-click a desktop icon to open it.\n"
	"Start > Programs lists every program.\n"
	"Ctrl+A closes the desktop at any time.\n"
	"Start > Shut Down... to turn off safely.\n"
	"\n"
	"At the # prompt, type sxdesk to come back.";

/* ---------- state ---------- */

static GR_WINDOW_ID desk, bar, dlg;
static GR_GC_ID gc, gcb;		/* gc: text etc, gcb: bitmaps */
static int scr_w, scr_h;

struct menu {
	GR_WINDOW_ID wid;		/* 0 when closed */
	const struct mitem *items;
	int n;
	int x, y, w, h;
	int sel;			/* highlighted item or -1 */
	int banner;			/* top level menu has the banner */
	int item_h;
	int open_sub;			/* item whose submenu is open, or -1 */
};
static struct menu menus[2];		/* 0 = Start menu, 1 = submenu */
static int kbd_level;			/* menu the arrow keys move in */

static int desk_sel = -1;		/* selected desktop icon */
static int last_click_icon = -1;
static GR_TIMEOUT last_click_time;

static int dlg_choice;			/* 0 shut down, 1 restart, 2 exit */
static int dlg_pressed = -1;		/* button held down: 0 yes, 1 no */

static unsigned int mem_free, mem_total;
static int mem_valid;
static int last_min = -1;

static signed char lut[128];		/* art letter -> colour index */
static const char art_keys[] = "kbgtrmoldBGCRMyw";
static const GR_COLOR art_cols[16] = {
	GR_RGB(0, 0, 0),       GR_RGB(0, 0, 128),     GR_RGB(0, 128, 0),
	GR_RGB(0, 128, 128),   GR_RGB(128, 0, 0),     GR_RGB(128, 0, 128),
	GR_RGB(128, 64, 0),    GR_RGB(192, 192, 192), GR_RGB(128, 128, 128),
	GR_RGB(0, 0, 255),     GR_RGB(0, 255, 0),     GR_RGB(0, 255, 255),
	GR_RGB(255, 0, 0),     GR_RGB(255, 0, 255),   GR_RGB(255, 255, 0),
	GR_RGB(255, 255, 255),
};

/* ---------- processes ---------- */

static void exitwait(void)
{
	signal(SIGCHLD, SIG_IGN);
	GrClose();
	/* let the programs we started finish before the shell gets the tty */
	while (waitpid(-1, NULL, 0) != -1)
		continue;
	exit(0);
}

/* SIGTERM: stop our whole process group (programs and Nano-X), then exit */
static void sigterm(int sig)
{
	signal(SIGTERM, SIG_IGN);
	kill(-getpid(), SIGTERM);
	exitwait();
}

/*
 * Nano-X has gone (Ctrl+A, or /bin/shutdown stopped it). On ELKS the
 * client library doesn't always notice a dead server and can wait for
 * it forever, which left a blank screen and no prompt. So stop our
 * programs and leave as soon as the server process ends.
 */
static void server_gone(void)
{
	signal(SIGCHLD, SIG_DFL);
	signal(SIGTERM, SIG_IGN);
	kill(-getpid(), SIGTERM);
	while (waitpid(-1, NULL, 0) != -1)	/* let scripts that ignore it finish */
		continue;
	_exit(0);
}

static pid_t server_pid = -1;		/* Nano-X, if we started it */

static void reaper(int sig)
{
	pid_t pid;

	signal(SIGCHLD, reaper);
	while ((pid = waitpid(-1, NULL, WNOHANG)) > 0) {
		if (pid == server_pid ||
		    (server_pid < 0 && access(GR_NAMED_SOCKET, F_OK) < 0))
			server_gone();
	}
}

/* start Nano-X ourselves (not via GrOpen), so we know its process id */
static void start_server(void)
{
	struct timeval tv;
	int i;

	if (access(GR_NAMED_SOCKET, F_OK) == 0)
		return;			/* already running */
	server_pid = vfork();
	if (server_pid == 0) {
		execl("/bin/nano-x", "nano-x", (char *)NULL);
		_exit(1);
	}
	if (server_pid < 0)
		return;
	for (i = 0; i < 150 && access(GR_NAMED_SOCKET, F_OK) < 0; i++) {
		tv.tv_sec = 0;		/* wait up to 15 s for its socket */
		tv.tv_usec = 100000L;
		select(0, NULL, NULL, NULL, &tv);
	}
}

/* start BINDIR/prog with up to one argument */
static void run(const char *prog, const char *arg)
{
	char path[48];

	if (prog[0] == '/')
		strncpy(path, prog, sizeof(path) - 1);
	else
		snprintf(path, sizeof(path), BINDIR "%s", prog);
	path[sizeof(path) - 1] = '\0';
	if (vfork() == 0) {
		execl(path, prog, arg, (char *)NULL);
		_exit(1);
	}
}

/* run a shell command line, without waiting */
static void run_sh(const char *cmd)
{
	if (vfork() == 0) {
		execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
		_exit(1);
	}
}

/*
 * run a shell script. The ELKS kernel can't exec "#!" scripts (only the
 * shell falls back to running them), so start /bin/sh with the script as
 * its argument. $0 is then the script's path, which /bin/shutdown uses to
 * tell shutdown from reboot.
 */
static void run_script(const char *path)
{
	if (vfork() == 0) {
		execl("/bin/sh", "sh", path, (char *)NULL);
		_exit(1);
	}
}

static void message(const char *title, const char *text)
{
	if (vfork() == 0) {
		execl(BINDIR "nxmsg", "nxmsg", "-ta", "1", title, text, (char *)NULL);
		_exit(1);
	}
}

static void open_image_viewer(void)
{
	/* pick a file with nxselect ("[]" = cancelled), show it with nxjpeg */
	run_sh("f=`" BINDIR "nxselect`; case \"$f\" in ''|'[]') ;; "
	       "*) exec " BINDIR "nxjpeg \"$f\" ;; esac");
}

static void set_mouse(const char *how)
{
	static char cmd[160];

	snprintf(cmd, sizeof(cmd),
		BINDIR "setmouse %s >/dev/null && exec " BINDIR "nxmsg -ta 0 Mouse "
		"'Saved. The new mouse setting is used\nfrom the next restart.'", how);
	run_sh(cmd);
}

/* ---------- drawing helpers ---------- */

static void init_lut(void)
{
	int i;

	memset(lut, -1, sizeof(lut));
	for (i = 0; i < 16; i++)
		lut[(int)art_keys[i]] = i;
}

/* draw size x size art (size <= 32) at x,y; '.' stays transparent */
static void draw_art(GR_DRAW_ID id, int x, int y, int size, const char *art)
{
	GR_BITMAP bits[64];
	int words = (size + 15) >> 4;
	int npix = size * size;
	unsigned int seen = 0;
	int c, i, px, py;

	for (i = 0; i < npix; i++) {
		c = lut[art[i] & 0x7f];
		if (c >= 0)
			seen |= 1U << c;
	}
	for (c = 0; c < 16; c++) {
		if (!(seen & (1U << c)))
			continue;
		memset(bits, 0, sizeof(bits));
		for (py = 0, i = 0; py < size; py++)
			for (px = 0; px < size; px++, i++)
				if (lut[art[i] & 0x7f] == c)
					bits[py * words + (px >> 4)] |= 0x8000 >> (px & 15);
		GrSetGCForeground(gcb, art_cols[c]);
		GrBitmap(id, gcb, x, y, size, size, bits);
	}
}

static void fill(GR_DRAW_ID id, GR_COLOR col, int x, int y, int w, int h)
{
	GrSetGCForeground(gc, col);
	GrFillRect(id, gc, x, y, w, h);
}

static void hline(GR_DRAW_ID id, GR_COLOR col, int x0, int x1, int y)
{
	GrSetGCForeground(gc, col);
	GrLine(id, gc, x0, y, x1, y);
}

static void vline(GR_DRAW_ID id, GR_COLOR col, int x, int y0, int y1)
{
	GrSetGCForeground(gc, col);
	GrLine(id, gc, x, y0, x, y1);
}

/* one line box: tl colour top/left, br colour bottom/right */
static void box3d(GR_DRAW_ID id, int x, int y, int w, int h, GR_COLOR tl, GR_COLOR br)
{
	hline(id, tl, x, x + w - 2, y);
	vline(id, tl, x, y, y + h - 2);
	hline(id, br, x, x + w - 1, y + h - 1);
	vline(id, br, x + w - 1, y, y + h - 1);
}

/* Win95 raised (button, window, menu) or sunken (pressed button) edge */
static void raised(GR_DRAW_ID id, int x, int y, int w, int h)
{
	box3d(id, x, y, w, h, C_FACE, C_BLACK);
	box3d(id, x + 1, y + 1, w - 2, h - 2, C_WHITE, C_DKGRAY);
}

static void pressed(GR_DRAW_ID id, int x, int y, int w, int h)
{
	box3d(id, x, y, w, h, C_BLACK, C_WHITE);
	box3d(id, x + 1, y + 1, w - 2, h - 2, C_DKGRAY, C_FACE);
}

static int text_width(const char *s)
{
	GR_SIZE w, h, b;

	GrGetGCTextSize(gc, (void *)s, -1, GR_TFASCII, &w, &h, &b);
	return w;
}

static void text(GR_DRAW_ID id, GR_COLOR col, int x, int y, const char *s)
{
	GrSetGCForeground(gc, col);
	GrText(id, gc, x, y, (void *)s, -1, GR_TFASCII | GR_TFTOP);
}

static void bold(GR_DRAW_ID id, GR_COLOR col, int x, int y, const char *s)
{
	text(id, col, x, y, s);
	text(id, col, x + 1, y, s);
}

static int in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
	return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

/* ---------- taskbar ---------- */

static void update_memory(void)
{
#ifdef ELKS
	static int fd = -1;
	struct mem_usage mu;

	if (fd < 0)
		fd = open("/dev/kmem", O_RDONLY);
	mem_valid = fd >= 0 && ioctl(fd, MEM_GETUSAGE, &mu) == 0;
	if (mem_valid) {
		mem_total = mu.main_used + mu.main_free;
		mem_free = mu.main_free;
	}
#endif
}

static void tray_text(char *buf, int size)
{
	time_t t = time(NULL);
	struct tm *tm = localtime(&t);
	int h = tm->tm_hour % 12;

	if (h == 0)
		h = 12;
	if (mem_valid)
		snprintf(buf, size, "%uK free   %d:%02d %s", mem_free, h, tm->tm_min,
			tm->tm_hour < 12 ? "AM" : "PM");
	else
		snprintf(buf, size, "%d:%02d %s", h, tm->tm_min,
			tm->tm_hour < 12 ? "AM" : "PM");
	last_min = tm->tm_min;
}

static int tray_x, tray_w;

static void draw_tray(void)
{
	char buf[40];
	int w;

	tray_text(buf, sizeof(buf));
	w = text_width(buf) + 18;
	if (w < tray_w)			/* got narrower: clear the old part */
		fill(bar, C_FACE, tray_x, START_Y, tray_w - w, START_H);
	tray_w = w;
	tray_x = scr_w - tray_w - 2;
	fill(bar, C_FACE, tray_x + 1, START_Y + 1, tray_w - 2, START_H - 2);
	box3d(bar, tray_x, START_Y, tray_w, START_H, C_DKGRAY, C_WHITE);
	text(bar, C_BLACK, tray_x + 9, START_Y + 4, buf);
}

static void draw_start_button(void)
{
	int down = menus[0].wid != 0;
	int d = down ? 1 : 0;

	fill(bar, C_FACE, START_X, START_Y, START_W, START_H);
	if (down)
		pressed(bar, START_X, START_Y, START_W, START_H);
	else
		raised(bar, START_X, START_Y, START_W, START_H);
	draw_art(bar, START_X + 4 + d, START_Y + 3 + d, 16, ic_chip16);
	bold(bar, C_BLACK, START_X + 23 + d, START_Y + 4 + d, "Start");
}

static void draw_bar(void)
{
	hline(bar, C_FACE, 0, scr_w - 1, 0);
	hline(bar, C_WHITE, 0, scr_w - 1, 1);
	draw_start_button();
	draw_tray();
}

/* ---------- desktop ---------- */

static void icon_cell(int i, int *x, int *y)
{
	int per_col = (scr_h - BAR_H - 8) / CELL_H;

	*x = 4 + (i / per_col) * CELL_W;
	*y = 4 + (i % per_col) * CELL_H;
}

static void draw_desk_icon(int i)
{
	int x, y, tw, tx;
	const char *s = desk_icons[i].label;

	icon_cell(i, &x, &y);
	fill(desk, C_TEAL, x, y + ICON_TOP + 34, CELL_W, 16);
	draw_art(desk, x + (CELL_W - 32) / 2, y + ICON_TOP, 32, desk_icons[i].icon);
	tw = text_width(s);
	tx = x + (CELL_W - tw) / 2;
	if (i == desk_sel) {
		fill(desk, C_NAVY, tx - 2, y + ICON_TOP + 35, tw + 4, 14);
		/* dotted focus outline would go here; keep it simple */
	}
	text(desk, C_WHITE, tx, y + ICON_TOP + 35, s);
}

static void draw_desk(int ex, int ey, int ew, int eh)
{
	int i, x, y;

	for (i = 0; i < NDICONS; i++) {
		icon_cell(i, &x, &y);
		if (x < ex + ew && x + CELL_W > ex && y < ey + eh && y + CELL_H > ey)
			draw_desk_icon(i);
	}
}

static int desk_hit(int px, int py)
{
	int i, x, y;

	for (i = 0; i < NDICONS; i++) {
		icon_cell(i, &x, &y);
		if (in_rect(px, py, x + (CELL_W - 36) / 2, y + ICON_TOP - 2, 36, 36) ||
		    in_rect(px, py, x, y + ICON_TOP + 34, CELL_W, 16))
			return i;
	}
	return -1;
}

static void desk_select(int i)
{
	int old = desk_sel;

	desk_sel = i;
	if (old >= 0 && old != i)
		draw_desk_icon(old);
	if (i >= 0)
		draw_desk_icon(i);
}

/* ---------- actions ---------- */

static void open_dialog(void);

static void do_action(char act, const char *arg)
{
	switch (act) {
	case A_RUN:
		run(arg, NULL);
		break;
	case A_IMAGE:
		open_image_viewer();
		break;
	case A_HELP:
		message("Help", help_text);
		break;
	case A_MOUSE:
		set_mouse(arg);
		break;
	case A_SHUTDOWN:
		open_dialog();
		break;
	}
}

/* ---------- menus ---------- */

static int item_height(const struct menu *m, int i)
{
	return m->items[i].act == A_SEP ? SEP_H : m->item_h;
}

static int item_top(const struct menu *m, int i)
{
	int y = 3, k;

	for (k = 0; k < i; k++)
		y += item_height(m, k);
	return y;
}

static int menu_hit(const struct menu *m, int px, int py)
{
	int i, y = 3;

	if (px < 3 || px >= m->w - 3)
		return -1;
	for (i = 0; i < m->n; i++) {
		int h = item_height(m, i);
		if (py >= y && py < y + h)
			return m->items[i].act == A_SEP ? -1 : i;
		y += h;
	}
	return -1;
}

static void draw_item(struct menu *m, int i)
{
	const struct mitem *it = &m->items[i];
	int left = 3 + (m->banner ? BANNER_W : 0);
	int y = item_top(m, i);
	int h = item_height(m, i);
	int w = m->w - 3 - left;
	int sel = (i == m->sel);
	GR_COLOR fg = sel ? C_WHITE : C_BLACK;

	if (it->act == A_SEP) {
		fill(m->wid, C_FACE, left, y, w, h);
		hline(m->wid, C_DKGRAY, left + 1, left + w - 2, y + 3);
		hline(m->wid, C_WHITE, left + 1, left + w - 2, y + 4);
		return;
	}
	fill(m->wid, sel ? C_NAVY : C_FACE, left, y, w, h);
	if (it->icon)
		draw_art(m->wid, left + 4, y + (h - 16) / 2, 16, it->icon);
	text(m->wid, fg, left + 26, y + (h - 13) / 2, it->label);
	if (it->act == A_SUB) {		/* little right-pointing triangle */
		int ax = left + w - 10, ay = y + h / 2, k;
		for (k = 0; k < 4; k++)
			vline(m->wid, fg, ax + k, ay - 3 + k, ay + 3 - k);
	}
}

static void draw_menu(struct menu *m)
{
	int i;

	raised(m->wid, 0, 0, m->w, m->h);
	if (m->banner) {
		fill(m->wid, C_DKGRAY, 3, 3, BANNER_W, m->h - 6);
		GrSetGCForeground(gcb, C_WHITE);
		GrBitmap(m->wid, gcb, 3 + (BANNER_W - 16) / 2 + 1, m->h - 3 - BANNER_H - 4,
			16, BANNER_H, (GR_BITMAP *)banner_bits);
	}
	for (i = 0; i < m->n; i++)
		draw_item(m, i);
}

static void close_menu(int level)
{
	struct menu *m = &menus[level];

	if (level == 0)
		close_menu(1);
	if (!m->wid)
		return;
	GrDestroyWindow(m->wid);
	m->wid = 0;
	if (level == 1) {
		if (menus[0].wid)
			menus[0].open_sub = -1;
		if (kbd_level == 1)
			kbd_level = 0;
	} else {
		kbd_level = 0;
		draw_start_button();
	}
}

static void open_menu(int level, const struct mitem *items, int n, int x, int y_anchor)
{
	struct menu *m = &menus[level];
	int i, tw = 0;

	close_menu(level);
	m->items = items;
	m->n = n;
	m->banner = (level == 0);
	m->item_h = level == 0 ? TOP_ITEM_H : SUB_ITEM_H;
	m->sel = -1;
	m->open_sub = -1;
	for (i = 0; i < n; i++)
		if (items[i].label && text_width(items[i].label) > tw)
			tw = text_width(items[i].label);
	m->w = 6 + (m->banner ? BANNER_W : 0) + 26 + tw + 24;
	m->h = item_top(m, n) + 3;
	if (level == 0) {		/* above the Start button */
		m->x = START_X;
		m->y = scr_h - BAR_H - m->h + 1;
	} else {			/* beside the item, kept on screen */
		m->x = x;
		m->y = y_anchor;
		if (m->x + m->w > scr_w)
			m->x = scr_w - m->w;
		if (m->y + m->h > scr_h - BAR_H)
			m->y = scr_h - BAR_H - m->h;
	}
	m->wid = GrNewWindowEx(GR_WM_PROPS_NODECORATE, "menu", GR_ROOT_WINDOW_ID,
		m->x, m->y, m->w, m->h, C_FACE);
	GrSelectEvents(m->wid, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN |
		GR_EVENT_MASK_MOUSE_MOTION | GR_EVENT_MASK_KEY_DOWN |
		GR_EVENT_MASK_FOCUS_OUT);
	GrMapWindow(m->wid);
	GrRaiseWindow(m->wid);
	if (level == 0) {
		GrSetFocus(m->wid);
		draw_start_button();
	}
}

static void open_submenu(int i)
{
	struct menu *m = &menus[0];
	int s = m->items[i].sub;

	if (m->open_sub == i && menus[1].wid)
		return;
	open_menu(1, submenus[s].items, submenus[s].n,
		m->x + m->w - 3, m->y + item_top(m, i) - 3);
	m->open_sub = i;
}

static void menu_select(int level, int i)
{
	struct menu *m = &menus[level];
	int old = m->sel;

	if (old == i)
		return;
	m->sel = i;
	if (old >= 0)
		draw_item(m, old);
	if (i >= 0)
		draw_item(m, i);
}

static void menu_activate(int level, int i)
{
	const struct mitem *it = &menus[level].items[i];

	if (it->act == A_SUB) {
		open_submenu(i);
		return;
	}
	close_menu(0);
	do_action(it->act, it->arg);
}

static int menu_level(GR_WINDOW_ID wid)
{
	if (menus[0].wid && wid == menus[0].wid)
		return 0;
	if (menus[1].wid && wid == menus[1].wid)
		return 1;
	return -1;
}

static void menu_motion(int level, int x, int y)
{
	int i = menu_hit(&menus[level], x, y);

	if (i < 0)
		return;
	kbd_level = level;
	menu_select(level, i);
	if (level == 0) {
		if (menus[0].items[i].act == A_SUB)
			open_submenu(i);
		else
			close_menu(1);
	}
}

static void menu_step(struct menu *m, int dir)
{
	int i = m->sel, k;

	for (k = 0; k < m->n; k++) {
		i = (i < 0 && dir < 0) ? m->n - 1 : (i + dir + m->n) % m->n;
		if (m->items[i].act != A_SEP)
			break;
	}
	menu_select(m - menus, i);
}

static void menu_key(GR_KEY key)
{
	struct menu *m = &menus[kbd_level];

	switch (key) {
	case MWKEY_UP:
		menu_step(m, -1);
		break;
	case MWKEY_DOWN:
		menu_step(m, 1);
		break;
	case MWKEY_RIGHT:
		if (kbd_level == 0 && m->sel >= 0 && m->items[m->sel].act == A_SUB) {
			open_submenu(m->sel);
			kbd_level = 1;
			menu_step(&menus[1], 1);
		}
		break;
	case MWKEY_LEFT:
		if (kbd_level == 1)
			close_menu(1);
		break;
	case MWKEY_ENTER:
	case '\n':
		if (m->sel >= 0) {
			if (kbd_level == 0 && m->items[m->sel].act == A_SUB) {
				open_submenu(m->sel);
				kbd_level = 1;
				menu_step(&menus[1], 1);
			} else
				menu_activate(kbd_level, m->sel);
		}
		break;
	case MWKEY_ESCAPE:
		close_menu(kbd_level);
		break;
	}
}

/* ---------- Shut Down dialog ---------- */

#define DLG_W		330
#define DLG_H		150
#define BTN_W		75
#define BTN_H		23
#define BTN_Y		(DLG_H - BTN_H - 12)
#define BTN1_X		(DLG_W / 2 - BTN_W - 4)
#define BTN2_X		(DLG_W / 2 + 4)
#define OPT_X		60
#define OPT_Y		38
#define OPT_H		20

static const char *const dlg_opts[] = {
	"Shut down the computer?",
	"Restart the computer?",
	"Close the desktop and go to the # prompt?",
};

static void draw_dlg_button(int which)
{
	int x = which ? BTN2_X : BTN1_X;
	const char *s = which ? "No" : "Yes";
	int d = (dlg_pressed == which);

	fill(dlg, C_FACE, x, BTN_Y, BTN_W, BTN_H);
	if (which == 0) {		/* default button: extra black frame */
		GrSetGCForeground(gc, C_BLACK);
		GrRect(dlg, gc, x, BTN_Y, BTN_W, BTN_H);
		if (d)
			box3d(dlg, x + 1, BTN_Y + 1, BTN_W - 2, BTN_H - 2, C_DKGRAY, C_DKGRAY);
		else
			raised(dlg, x + 1, BTN_Y + 1, BTN_W - 2, BTN_H - 2);
	} else if (d)
		pressed(dlg, x, BTN_Y, BTN_W, BTN_H);
	else
		raised(dlg, x, BTN_Y, BTN_W, BTN_H);
	text(dlg, C_BLACK, x + (BTN_W - text_width(s)) / 2 + d, BTN_Y + 5 + d, s);
}

static void draw_dlg_option(int i)
{
	draw_art(dlg, OPT_X, OPT_Y + i * OPT_H + 1, 12,
		i == dlg_choice ? ic_radio_on12 : ic_radio_off12);
	text(dlg, C_BLACK, OPT_X + 18, OPT_Y + i * OPT_H, dlg_opts[i]);
}

static void draw_dlg(void)
{
	int i;

	draw_art(dlg, 14, 14, 32, ic_computer32);
	text(dlg, C_BLACK, OPT_X, 14, "Are you sure you want to:");
	for (i = 0; i < 3; i++)
		draw_dlg_option(i);
	draw_dlg_button(0);
	draw_dlg_button(1);
}

static void open_dialog(void)
{
	GR_WM_PROPERTIES props;

	if (dlg) {
		GrRaiseWindow(dlg);
		GrSetFocus(dlg);
		return;
	}
	dlg_choice = 0;
	dlg_pressed = -1;
	dlg = GrNewWindowEx(GR_WM_PROPS_APPFRAME | GR_WM_PROPS_CAPTION |
		GR_WM_PROPS_CLOSEBOX | GR_WM_PROPS_NORESIZE, "Shut Down SX-ELKS",
		GR_ROOT_WINDOW_ID, (scr_w - DLG_W) / 2, (scr_h - BAR_H - DLG_H) / 2 - 10,
		DLG_W, DLG_H, C_FACE);
	GrSelectEvents(dlg, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN |
		GR_EVENT_MASK_BUTTON_UP | GR_EVENT_MASK_KEY_DOWN |
		GR_EVENT_MASK_CLOSE_REQ);
	GrMapWindow(dlg);
	GrSetFocus(dlg);
	(void)props;
}

static void close_dialog(void)
{
	if (dlg)
		GrDestroyWindow(dlg);
	dlg = 0;
}

static void dlg_choose(int i)
{
	int old = dlg_choice;

	dlg_choice = i;
	draw_dlg_option(old);
	draw_dlg_option(i);
}

static void dlg_yes(void)
{
	int choice = dlg_choice;

	close_dialog();
	switch (choice) {
	case 0:		/* the scripts close Nano-X, remove its socket, halt/reboot */
		run_script("/bin/shutdown");
		break;
	case 1:
		run_script("/bin/reboot");
		break;
	case 2:
		sigterm(SIGTERM);
		break;
	}
}

static void dlg_button_down(int x, int y)
{
	int i;

	for (i = 0; i < 3; i++)
		if (in_rect(x, y, OPT_X - 2, OPT_Y + i * OPT_H - 2, DLG_W - OPT_X - 10, OPT_H))
			dlg_choose(i);
	if (in_rect(x, y, BTN1_X, BTN_Y, BTN_W, BTN_H))
		dlg_pressed = 0;
	else if (in_rect(x, y, BTN2_X, BTN_Y, BTN_W, BTN_H))
		dlg_pressed = 1;
	else
		return;
	draw_dlg_button(dlg_pressed);
}

static void dlg_button_up(int x, int y)
{
	int p = dlg_pressed;

	if (p < 0)
		return;
	dlg_pressed = -1;
	draw_dlg_button(p);
	if (!in_rect(x, y, p ? BTN2_X : BTN1_X, BTN_Y, BTN_W, BTN_H))
		return;
	if (p == 0)
		dlg_yes();
	else
		close_dialog();
}

static void dlg_key(GR_KEY key)
{
	switch (key) {
	case MWKEY_UP:
		dlg_choose((dlg_choice + 2) % 3);
		break;
	case MWKEY_DOWN:
		dlg_choose((dlg_choice + 1) % 3);
		break;
	case MWKEY_ENTER:
	case '\n':
		dlg_yes();
		break;
	case MWKEY_ESCAPE:
		close_dialog();
		break;
	}
}

/* ---------- events ---------- */

static void desk_button(GR_EVENT_BUTTON *e)
{
	int i = desk_hit(e->x, e->y);

	close_menu(0);
	GrSetFocus(desk);
	desk_select(i);
	if (i >= 0 && i == last_click_icon &&
	    e->time - last_click_time < (GR_TIMEOUT)DCLICK_MS) {
		last_click_icon = -1;
		do_action(desk_icons[i].act, desk_icons[i].arg);
		return;
	}
	last_click_icon = i;
	last_click_time = e->time;
}

static void desk_key(GR_KEY key)
{
	switch (key) {
	case MWKEY_UP:
	case MWKEY_LEFT:
		desk_select(desk_sel <= 0 ? NDICONS - 1 : desk_sel - 1);
		break;
	case MWKEY_DOWN:
	case MWKEY_RIGHT:
		desk_select(desk_sel < 0 ? 0 : (desk_sel + 1) % NDICONS);
		break;
	case MWKEY_ENTER:
	case '\n':
		if (desk_sel >= 0)
			do_action(desk_icons[desk_sel].act, desk_icons[desk_sel].arg);
		break;
	case ' ':			/* Space opens the Start menu */
		open_menu(0, start_menu, NITEMS(start_menu), 0, 0);
		break;
	}
}

static void bar_button(GR_EVENT_BUTTON *e)
{
	if (in_rect(e->x, e->y, START_X, START_Y, START_W, START_H)) {
		if (menus[0].wid)
			close_menu(0);
		else
			open_menu(0, start_menu, NITEMS(start_menu), 0, 0);
	} else
		close_menu(0);
}

static int is_ours(GR_WINDOW_ID w)
{
	return w == desk || w == bar || w == menus[0].wid || w == menus[1].wid;
}

static void handle(GR_EVENT *ev)
{
	int level;

	switch (ev->type) {
	case GR_EVENT_TYPE_EXPOSURE:
		if (ev->exposure.wid == desk)
			draw_desk(ev->exposure.x, ev->exposure.y,
				ev->exposure.width, ev->exposure.height);
		else if (ev->exposure.wid == bar)
			draw_bar();
		else if (dlg && ev->exposure.wid == dlg)
			draw_dlg();
		else if ((level = menu_level(ev->exposure.wid)) >= 0)
			draw_menu(&menus[level]);
		break;

	case GR_EVENT_TYPE_BUTTON_DOWN:
		if (ev->button.wid == desk)
			desk_button(&ev->button);
		else if (ev->button.wid == bar)
			bar_button(&ev->button);
		else if (dlg && ev->button.wid == dlg)
			dlg_button_down(ev->button.x, ev->button.y);
		else if ((level = menu_level(ev->button.wid)) >= 0) {
			int i = menu_hit(&menus[level], ev->button.x, ev->button.y);
			if (i >= 0)
				menu_activate(level, i);
		}
		break;

	case GR_EVENT_TYPE_BUTTON_UP:
		if (dlg && ev->button.wid == dlg)
			dlg_button_up(ev->button.x, ev->button.y);
		break;

	case GR_EVENT_TYPE_MOUSE_MOTION:
		if ((level = menu_level(ev->mouse.wid)) >= 0)
			menu_motion(level, ev->mouse.x, ev->mouse.y);
		break;

	case GR_EVENT_TYPE_KEY_DOWN:
		if (menus[0].wid)
			menu_key(ev->keystroke.ch);
		else if (dlg && ev->keystroke.wid == dlg)
			dlg_key(ev->keystroke.ch);
		else if (ev->keystroke.wid == desk)
			desk_key(ev->keystroke.ch);
		break;

	case GR_EVENT_TYPE_FOCUS_OUT:
		/* another window was clicked: close the Start menu */
		if (menus[0].wid && ev->general.wid == menus[0].wid)
			close_menu(0);
		break;

	case GR_EVENT_TYPE_CHLD_UPDATE:
		/* a new window appeared: keep the taskbar (and menus) on top */
		if (ev->update.utype == GR_UPDATE_MAP && !is_ours(ev->update.subwid)) {
			GrRaiseWindow(bar);
			if (menus[0].wid)
				GrRaiseWindow(menus[0].wid);
			if (menus[1].wid)
				GrRaiseWindow(menus[1].wid);
		}
		break;

	case GR_EVENT_TYPE_CLOSE_REQ:
		if (dlg && ev->general.wid == dlg)
			close_dialog();
		break;
	}
}

int main(int argc, char **argv)
{
	GR_SCREEN_INFO si;
	GR_EVENT ev;
	time_t next_mem = 0;

	signal(SIGCHLD, reaper);
	signal(SIGTERM, sigterm);
	signal(SIGHUP, SIG_IGN);
	setsid();
#ifdef ELKS
	start_server();
#endif

	if (GrOpen() < 0) {
		fprintf(stderr, "sxdesk: cannot open Nano-X\n");
		return 1;
	}
	init_lut();
	GrGetScreenInfo(&si);
	scr_w = si.cols;
	scr_h = si.rows;

	gc = GrNewGC();
	GrSetGCUseBackground(gc, GR_FALSE);
	gcb = GrNewGC();
	GrSetGCUseBackground(gcb, GR_FALSE);

	desk = GrNewWindowEx(GR_WM_PROPS_NODECORATE, "desktop", GR_ROOT_WINDOW_ID,
		0, 0, scr_w, scr_h - BAR_H, C_TEAL);
	GrSelectEvents(desk, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN |
		GR_EVENT_MASK_KEY_DOWN | GR_EVENT_MASK_CLOSE_REQ);
	bar = GrNewWindowEx(GR_WM_PROPS_NODECORATE, "taskbar", GR_ROOT_WINDOW_ID,
		0, scr_h - BAR_H, scr_w, BAR_H, C_FACE);
	GrSelectEvents(bar, GR_EVENT_MASK_EXPOSURE | GR_EVENT_MASK_BUTTON_DOWN);
	GrSelectEvents(GR_ROOT_WINDOW_ID, GR_EVENT_MASK_CHLD_UPDATE);

	GrMapWindow(desk);
	GrLowerWindow(desk);
	GrMapWindow(bar);
	GrSetFocus(desk);

	for (;;) {
		time_t now;

		GrGetNextEventTimeout(&ev, 1000L);
		if (ev.type != GR_EVENT_TYPE_TIMEOUT && ev.type != GR_EVENT_TYPE_NONE)
			handle(&ev);

		now = time(NULL);
		if (now >= next_mem) {
			update_memory();
			next_mem = now + 10;
			draw_tray();
		} else {
			struct tm *tm = localtime(&now);
			if (tm->tm_min != last_min)
				draw_tray();
		}
	}
	return 0;
}
