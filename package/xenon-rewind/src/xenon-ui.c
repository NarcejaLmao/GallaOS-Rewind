/*
 * xenon-ui.c - GallaOS-Rewind launcher for the MiniLoong Pocket 1.
 *
 * The plain Xenon shell (background, header, clock, battery, tiles, footer) with
 * empty Games and Settings menus behind it, plus restart and power off.
 * Drawing code is taken from GallaOS-Xenon (MIT, see LICENSE).
 */
#define _GNU_SOURCE
#include <SDL.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <math.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* PNG, JPEG, BMP, GIF and TGA artwork */
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "xenon-pixel.h"
#include "xenon-fb.h"

#ifndef GALLAOS_VERSION
#define GALLAOS_VERSION "dev"                  /* the build passes the real one */
#endif

#ifndef GALLAOS_BUILD_ID
#define GALLAOS_BUILD_ID "dev"                 /* new for every build.sh run */
#endif

#define MARGIN 8

static SDL_Renderer *ren;
static SDL_Surface *canvas;
static SDL_Texture *tex_font, *tex_bg, *tex_icon[ICON_COUNT];
typedef struct { Uint8 r, g, b; } Col;

/* Launcher palettes. Crimson preserves the original GallaOS appearance. */
enum { SC_CRIMSON, SC_OCEAN, SC_EMERALD, SC_VIOLET, SC_AMBER, SC_MONO, NSCHEME };
static const char *const SCHEME_NAME[NSCHEME] = {
	"Crimson", "Ocean", "Emerald", "Violet", "Amber", "Monochrome"
};
static int color_scheme = SC_CRIMSON;
static Col K_BLACK = { 8, 0, 3 }, K_WHITE = { 255, 244, 244 }, K_DIM = { 216, 168, 172 },
	K_RED = { 232, 40, 52 }, K_REDL = { 255, 112, 120 }, K_REDM = { 150, 18, 32 },
	K_PANEL = { 44, 6, 14 }, K_SHADE = { 24, 0, 6 },
	K_GREEN = { 72, 208, 96 }, K_BOLT = { 255, 212, 48 };
static Col tint(Col c) { return c; }

static void apply_color_scheme(void)
{
	static const Col palettes[NSCHEME][8] = {
		/* black, white, dim, accent, accent-light, accent-dark, panel, shade */
		{ {8,0,3}, {255,244,244}, {216,168,172}, {232,40,52}, {255,112,120}, {150,18,32}, {44,6,14}, {24,0,6} },
		{ {3,8,16}, {235,248,255}, {155,194,216}, {35,155,232}, {112,205,255}, {18,82,150}, {8,30,52}, {3,14,26} },
		{ {3,13,7}, {238,255,242}, {164,207,174}, {42,178,92}, {112,232,150}, {20,108,56}, {10,42,24}, {4,20,11} },
		{ {11,5,18}, {249,242,255}, {196,174,216}, {158,76,220}, {204,148,255}, {91,35,145}, {40,18,58}, {20,8,30} },
		{ {18,10,2}, {255,249,232}, {220,194,150}, {224,139,32}, {255,194,92}, {145,78,12}, {54,32,8}, {26,16,4} },
		{ {8,8,8}, {250,250,250}, {180,180,180}, {170,170,170}, {230,230,230}, {90,90,90}, {42,42,42}, {20,20,20} }
	};
	const Col *p = palettes[color_scheme];
	K_BLACK=p[0]; K_WHITE=p[1]; K_DIM=p[2]; K_RED=p[3]; K_REDL=p[4];
	K_REDM=p[5]; K_PANEL=p[6]; K_SHADE=p[7];
}

#define COLOR_SCHEME_FILE "/userdata/color-scheme"
static void load_color_scheme(void)
{
	FILE *f = fopen(COLOR_SCHEME_FILE, "r");
	int value = SC_CRIMSON;
	if (f) { if (fscanf(f, "%d", &value) != 1) value = SC_CRIMSON; fclose(f); }
	color_scheme = value >= 0 && value < NSCHEME ? value : SC_CRIMSON;
	apply_color_scheme();
}
static void save_color_scheme(void)
{
	FILE *f = fopen(COLOR_SCHEME_FILE, "w");
	if (!f) return;
	fprintf(f, "%d\n", color_scheme);
	fclose(f);
}

/* 12-hour by default; chosen under Customizability */
static const char *clock_file = "/userdata/clock-format";
static int clock_24h;

static const char *clock_format(void) { return clock_24h ? "%H:%M" : "%I:%M %p"; }

static void load_clock_format(void)
{
	FILE *f = fopen(clock_file, "r");
	int value = 0;
	if (f) { if (fscanf(f, "%d", &value) != 1) value = 0; fclose(f); }
	clock_24h = value == 1;
}

static void save_clock_format(void)
{
	FILE *f = fopen(clock_file, "w");
	if (!f) return;
	fprintf(f, "%d\n", clock_24h);
	fclose(f);
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ------------------------------------------------------- render helpers */

static void rect_a(int x, int y, int w, int h, Col c, int a)
{
	SDL_Rect r = { x, y, w, h };
	if (w <= 0 || h <= 0) return;
	SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, (Uint8)a);
	SDL_RenderFillRect(ren, &r);
}

static void rect(int x, int y, int w, int h, Col c) { rect_a(x, y, w, h, c, 255); }

static void pbox(int x, int y, int w, int h, Col fill, Col border)
{
	rect(x + 1, y, w - 2, h, border);
	rect(x, y + 1, w, h - 2, border);
	rect(x + 1, y + 1, w - 2, h - 2, fill);
}

static void pshadow(int x, int y, int w, int h, int a)
{
	rect_a(x + 2, y + 2, w, h, K_BLACK, a);
}

enum { T_L = 0, T_C = 1, T_R = 2, T_BOLD = 4, T_FLAT = 8 };
static void bake_font(void)
{
	const int cols = 16, cw = 8, ch = 10;
	int rows = (PXF_NGLYPH + cols - 1) / cols;
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, cols * cw, rows * ch, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return;
	SDL_FillRect(s, NULL, 0);
	for (int g = 0; g < PXF_NGLYPH; g++)
		for (int y = 0; y < PXF_H; y++)
			for (int x = 0; x < PXF_W; x++)
				if (px_font[g][y] & (0x10 >> x)) {
					Uint8 *p = (Uint8 *)s->pixels + ((g / cols) * ch + y) * s->pitch +
						   ((g % cols) * cw + x) * 4;
					p[0] = p[1] = p[2] = p[3] = 255;
				}
	tex_font = SDL_CreateTextureFromSurface(ren, s);
	SDL_FreeSurface(s);
	if (tex_font) SDL_SetTextureBlendMode(tex_font, SDL_BLENDMODE_BLEND);
}

static int utf8_next(const char **pp)
{
	const unsigned char *p = (const unsigned char *)*pp;
	int c = *p, n, cp;
	if (c < 0x80) { *pp += 1; return c; }
	if ((c & 0xE0) == 0xC0) { n = 1; cp = c & 0x1F; }
	else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; }
	else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; }
	else { *pp += 1; return '?'; }
	for (int i = 1; i <= n; i++) {
		if ((p[i] & 0xC0) != 0x80) { *pp += i; return '?'; }
		cp = (cp << 6) | (p[i] & 0x3F);
	}
	*pp += n + 1;
	return cp;
}

static int glyph_of(int cp)
{
	static const char fold[] =
		"AAAAAAACEEEEIIII" "DNOOOOOxOUUUUYTs"
		"aaaaaaaceeeeiiii" "dnooooo/ouuuuyty";
	if (cp >= 0xC0 && cp <= 0xFF) cp = fold[cp - 0xC0];
	if (cp >= 32 && cp < 127) return cp - 32;
	if (cp == 0x2605) return GLYPH_STAR;
	return '?' - 32;
}

static int text_len(const char *s)
{
	int n = 0;
	while (*s) { utf8_next(&s); n++; }
	return n;
}

static int text_w(const char *s, int sc, int fl)
{
	int n = text_len(s);
	if (!n) return 0;
	/* bold smears each glyph 1px right, so it also gets 1px more spacing */
	return n * (PXF_ADV + ((fl & T_BOLD) ? 1 : 0)) * sc - sc;
}

static void draw_glyph(int g, int x, int y, int sc, Col c, int a)
{
	const int cols = 16, cw = 8, ch = 10;
	SDL_Rect src = { (g % cols) * cw, (g / cols) * ch, PXF_W, PXF_H };
	SDL_Rect dst = { x, y, PXF_W * sc, PXF_H * sc };
	if (!tex_font) return;
	SDL_SetTextureColorMod(tex_font, c.r, c.g, c.b);
	SDL_SetTextureAlphaMod(tex_font, (Uint8)a);
	SDL_RenderCopy(ren, tex_font, &src, &dst);
}

static void run(const char *s, int sc, Col c, int x, int y, int bold, int a)
{
	for (; *s;) {
		int g = glyph_of(utf8_next(&s));
		draw_glyph(g, x, y, sc, c, a);
		if (bold && !PXF_NOSMEAR(g)) draw_glyph(g, x + sc, y, sc, c, a);
		x += (PXF_ADV + (bold ? 1 : 0)) * sc;
	}
}

static void text(const char *s, int sc, Col c, int x, int y, int fl, int a)
{
	int w;
	if (!s || !*s) return;
	w = text_w(s, sc, fl);
	if (fl & T_R) x -= w;
	else if (fl & T_C) x -= w / 2;
	if (!(fl & T_FLAT)) run(s, sc, K_SHADE, x + sc, y + sc, fl & T_BOLD, a * 7 / 10);
	run(s, sc, c, x, y, fl & T_BOLD, a);
}

static void bake_icons(void)
{
	for (int i = 0; i < ICON_COUNT; i++) {
		if (tex_icon[i]) { SDL_DestroyTexture(tex_icon[i]); tex_icon[i] = NULL; }
	}
	const Col tone[4] = { { 0, 0, 0 }, K_WHITE, K_REDL, K_REDM };
	for (int i = 0; i < ICON_COUNT; i++) {
		SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 16, 16, 32, SDL_PIXELFORMAT_RGBA32);
		if (!s) continue;
		SDL_FillRect(s, NULL, 0);
		for (int y = 0; y < 16; y++)
			for (int x = 0; x < 16; x++) {
				int v = (px_icon[i][y] >> (30 - 2 * x)) & 3;
				Uint8 *p = (Uint8 *)s->pixels + y * s->pitch + x * 4;
				if (!v) continue;
				p[0] = tone[v].r; p[1] = tone[v].g; p[2] = tone[v].b; p[3] = 255;
			}
		tex_icon[i] = SDL_CreateTextureFromSurface(ren, s);
		SDL_FreeSurface(s);
		if (tex_icon[i]) SDL_SetTextureBlendMode(tex_icon[i], SDL_BLENDMODE_BLEND);
	}
}

static void draw_icon(int id, int x, int y, int sc, int dim)
{
	SDL_Rect d = { x, y, 16 * sc, 16 * sc };
	if (!tex_icon[id]) return;
	Col m = dim ? tint((Col){ 200, 170, 175 }) : (Col){ 255, 255, 255 };
	SDL_SetTextureColorMod(tex_icon[id], m.r, m.g, m.b);
	SDL_RenderCopy(ren, tex_icon[id], NULL, &d);
}

static void bake_bg(void)
{
	if (tex_bg) { SDL_DestroyTexture(tex_bg); tex_bg = NULL; }
	Col ramp[6] = { K_BLACK, K_SHADE, K_PANEL, K_REDM, K_RED, K_REDL };
	static const int bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_RGBA32);
	if (!s) return;
	for (int y = 0; y < LH; y++)
		for (int x = 0; x < LW; x++) {
			float f = 1.f - (x * 0.85f + y) / (LW * 0.85f + LH) * 1.55f;   /* 1 top-left .. 0 */
			float v = clampf(f, 0.f, 1.f) * 5.f;
			int lv = (int)v;
			if (lv < 5 && (v - lv) * 16.f > bayer[y & 3][x & 3] + 0.5f) lv++;
			Col c = tint(ramp[lv]);
			Uint8 *p = (Uint8 *)s->pixels + y * s->pitch + x * 4;
			p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = 255;
		}
	tex_bg = SDL_CreateTextureFromSurface(ren, s);
	SDL_FreeSurface(s);
}

#define NEMBER 22
static struct { float x, y, vy, ph; int sz; } ember[NEMBER];

static void init_embers(void)
{
	for (int i = 0; i < NEMBER; i++) {
		ember[i].x = (float)(rand() % LW);
		ember[i].y = (float)(rand() % LH);
		ember[i].vy = 4.f + (float)(rand() % 100) / 100.f * 9.f;
		ember[i].ph = (float)(rand() % 628) / 100.f;
		ember[i].sz = 1 + (rand() % 5 == 0);
	}
}

static void draw_background(float dt, float t)
{
	if (tex_bg) SDL_RenderCopy(ren, tex_bg, NULL, NULL);
	for (int i = 0; i < NEMBER; i++) {
		ember[i].y -= ember[i].vy * dt;
		if (ember[i].y < -3.f) { ember[i].y = LH + 2.f; ember[i].x = (float)(rand() % LW); }
		int x = (int)(ember[i].x + 3.f * sinf(t * 0.7f + ember[i].ph));
		rect_a(x, (int)ember[i].y, ember[i].sz, ember[i].sz, i & 1 ? K_REDL : K_RED,
		       ember[i].sz > 1 ? 110 : 80);
	}
}

static int batt_pct = -1, batt_chg;
static Uint32 batt_next;                   /* next status poll */
static const char *power_root = "/sys/class/power_supply";

static int read_supply(const char *name, const char *attr, char *v, size_t n)
{
	char p[PATH_MAX];
	snprintf(p, sizeof(p), "%s/%s/%s", power_root, name, attr);
	return read_file(p, v, n);
}

static long long supply_num(const char *name, const char *attr, long long def)
{
	char v[64];
	return read_supply(name, attr, v, sizeof(v)) ? def : atoll(v);
}

/* As AURKNIX does: show the kernel fuel gauge's own figure (its "capacity"
 * file) and leave the estimating to the driver. */
static void update_battery(Uint32 now)
{
	if (now < batt_next) return;
	batt_next = now + 500;
	char bat[NAME_MAX + 1] = "", v[64] = "";
	DIR *d = opendir(power_root);
	struct dirent *e;
	while (d && (e = readdir(d))) {
		char t[64];
		if (e->d_name[0] != '.' && !read_supply(e->d_name, "type", t, sizeof(t)) &&
		    !strncmp(t, "Battery", 7))
			snprintf(bat, sizeof(bat), "%s", e->d_name);
	}
	if (d) closedir(d);
	if (!*bat) { batt_pct = -1; batt_chg = 0; return; }
	if (read_supply(bat, "status", v, sizeof(v))) v[0] = 0;
	batt_chg = !strncmp(v, "Charging", 8);
	int pct = (int)supply_num(bat, "capacity", -1);
	batt_pct = pct < 0 ? -1 : clampi(pct, 0, 100);
}

static void draw_battery(int xr, int y)
{
	/* lightning bolt drawn over the icon, one row per entry: x offset, width */
	static const signed char bolt[][2] = {
		{ 3, 2 }, { 2, 2 }, { 1, 2 }, { 0, 3 }, { 0, 5 }, { 2, 3 }, { 2, 2 }, { 1, 2 }, { 0, 2 } };
	enum { ROWS = sizeof(bolt) / sizeof(bolt[0]) };
	char s[16];
	int bw = 15, bh = 7, bx = xr - bw - 1;
	if (batt_pct < 0) return;
	Col fill = batt_chg ? K_GREEN : batt_pct <= 15 ? K_REDL : K_WHITE;
	rect(bx, y, bw, 1, K_WHITE);
	rect(bx, y + bh - 1, bw, 1, K_WHITE);
	rect(bx, y, 1, bh, K_WHITE);
	rect(bx + bw - 1, y, 1, bh, K_WHITE);
	rect(bx + bw, y + 2, 1, 3, K_WHITE);
	rect(bx + 2, y + 2, clampi((bw - 4) * batt_pct / 100, 1, bw - 4), bh - 4, fill);
	if (batt_chg) {
		int cx = bx + 5, cy = y - 1;
		for (int i = 0; i < ROWS; i++)          /* dark outline first */
			rect(cx + bolt[i][0] - 1, cy + i - 1, bolt[i][1] + 2, 3, K_BLACK);
		for (int i = 0; i < ROWS; i++)
			rect(cx + bolt[i][0], cy + i, bolt[i][1], 1, K_BOLT);
	}
	snprintf(s, sizeof(s), "%d%%", batt_pct);
	text(s, 1, K_WHITE, bx - 4, y, T_R, 255);
}

static void draw_header(const char *title, int big)
{
	char tm[32];
	time_t now = time(NULL);
	struct tm lt;
	localtime_r(&now, &lt);
	strftime(tm, sizeof(tm), clock_format(), &lt);
	text(tm, 1, K_WHITE, MARGIN, 6, T_L, 255);
	if (big) text(title, 2, K_WHITE, LW / 2, 3, T_C | T_BOLD, 255);
	else     text(title, 1, K_WHITE, LW / 2, 6, T_C, 255);
	draw_battery(LW - MARGIN, 6);
	rect(0, 19, LW, 1, K_REDM);
	rect(0, 20, LW, 1, K_BLACK);
}

typedef struct { const char *glyph, *label; } Hint;
#define FOOT_Y (LH - MARGIN - 11)

static void button_cap(int x, int y, const char *g)
{
	rect(x + 1, y, 9, 11, K_WHITE);
	rect(x, y + 1, 11, 9, K_WHITE);
	rect(x + 1, y + 9, 9, 2, K_DIM);          /* bottom lip */
	text(g, 1, K_REDM, x + 3, y + 2, T_FLAT, 255);
}

static void draw_hints(const Hint *h, int n, int x, int y)
{
	for (int i = 0; i < n; i++) {
		button_cap(x, y, h[i].glyph);
		x += 15;
		text(h[i].label, 1, K_WHITE, x, y + 2, T_L, 255);
		x += text_w(h[i].label, 1, 0) + 10;
	}
}

static void draw_footer(const Hint *h, int n)
{
	rect_a(0, FOOT_Y - 6, LW, LH - FOOT_Y + 6, K_BLACK, 90);
	rect(0, FOOT_Y - 6, LW, 1, K_REDM);
	draw_hints(h, n, MARGIN, FOOT_Y);
}

/* ------------------------------------------------------------ main menu */

enum { E_GAMES, E_FAVS, E_HISTORY, E_APPS, E_SETTINGS, E_RESTART, E_POWEROFF, NENTRY };
static const char *const MAIN_LABEL[NENTRY] = { "Games", "Favorites", "History", "Applications", "Settings", "Restart", "Power Off" };
static const char *const MAIN_DESC[NENTRY] = { "Your games", "Games you starred", "Recently played",
					       "Your applications",
					       "Device settings", "Restart the device",
					       "Power the device off" };
static const int MAIN_ICON[NENTRY] = { ICON_APPS, ICON_STAR, ICON_HISTORY, ICON_WINDOW, ICON_GEAR, ICON_REBOOT, ICON_POWER };

static int sel, confirm = -1;                  /* confirm: entry awaiting a yes/no, or -1 */
static float main_zoom[NENTRY];
static int page = -1;                          /* open submenu, or -1 for the main menu */

#define TILE    44
#define TGAP    6
#define COLS    4                              /* four, then three centred below */
#define GRID_W  (COLS * TILE + (COLS - 1) * TGAP)
#define GRID_X  ((LW - GRID_W) / 2)
#define GRID_Y  40
#define LABEL_W 224

static void draw_main(float dt, Uint32 now)
{
	int bob = (now / 380) & 1;
	for (int pass = 0; pass < 2; pass++)           /* unfocused first, focused on top */
		for (int i = 0; i < NENTRY; i++) {
			if ((i == sel) != pass) continue;
			float target = i == sel ? 1.f : 0.f;
			main_zoom[i] += (target - main_zoom[i]) * (1.f - expf(-dt * 16.f));
			int lift = (int)(main_zoom[i] * 3.f + 0.5f);
			int x = GRID_X + i % COLS * (TILE + TGAP) + i / COLS * (TILE + TGAP) / 2;
			int y = GRID_Y + i / COLS * (TILE + TGAP) - lift;
			if (i == sel) {
				pshadow(x, y, TILE, TILE, 150);
				pbox(x, y, TILE, TILE, K_RED, K_WHITE);
				rect(x + 3, y + 2, TILE - 6, 1, K_REDL);               /* top gloss */
				draw_icon(MAIN_ICON[i], x + 6, y + 6 - bob, 2, 0);
			} else {
				pshadow(x, y, TILE, TILE, 90);
				pbox(x, y, TILE, TILE, K_PANEL, K_REDM);
				draw_icon(MAIN_ICON[i], x + 6, y + 6, 2, 1);
			}
		}

	int bx = (LW - LABEL_W) / 2, by = GRID_Y + 2 * TILE + TGAP + 14;
	pshadow(bx, by, LABEL_W, 24, 120);
	pbox(bx, by, LABEL_W, 24, K_REDM, K_REDL);
	text(MAIN_LABEL[sel], 2, K_WHITE, LW / 2, by + 5, T_C | T_BOLD, 255);
	draw_glyph(GLYPH_LEFT, bx + 6 - bob, by + 8, 1, K_REDL, 255);
	draw_glyph(GLYPH_RIGHT, bx + LABEL_W - 11 + bob, by + 8, 1, K_REDL, 255);
	text(MAIN_DESC[sel], 1, K_DIM, LW / 2, by + 24 + 10, T_C, 255);
}

/* ---------------------------------------------------------------- games */

#define ROM_ROOT "/mnt/share/Roms"
#define LIST_TOP 28
#define ROW_H    16
#define ROWS     (176 / ROW_H)
#define ART_ROOT "/mnt/share/Artwork"
#define COVER    104                           /* cover box, in canvas pixels */
#define PANEL_W  (COVER + 8)
#define PANEL_X  (LW - MARGIN - PANEL_W)
#define ART_SCALE 3                            /* the panel shows 3 pixels per canvas pixel */
#define ART_BOX  (COVER * ART_SCALE)

/* dir is also the system's short name on screen; rungame picks the core by it */
static const struct { const char *dir, *name, *ext[16]; } SYSTEMS[] = {
	{ "NES", "Nintendo Entertainment System", { "nes", "unf", "unif", "zip" } },
	{ "GB",  "Game Boy",                      { "gb", "gbc", "dmg", "zip" } },
	{ "GBC", "Game Boy Color",                { "gbc", "gb", "zip" } },
	{ "GBA", "Game Boy Advance",              { "gba", "zip" } },
	{ "SNES", "Super Nintendo",               { "sfc", "smc", "swc", "fig", "zip" } },
	{ "MegaDrive", "Sega Mega Drive / Genesis", { "mdx", "md", "smd", "gen", "bin" } },
	{ "Sega32X", "Sega 32X",                  { "32x" } },
	/* Disc images are launched through playlists/cue sheets, not raw tracks. */
	{ "SegaCD", "Sega CD / Mega-CD",           { "cue", "chd", "iso", "m3u", "bms" } },
	{ "MasterSystem", "Sega Master System / Mark III", { "sms" } },
	{ "GameGear", "Sega Game Gear",             { "gg" } },
	{ "SG1000", "Sega SG-1000",                 { "sg" } },
	{ "PICO", "Sega Pico",                      { "68k", "sgd" } },
	{ "C64", "Commodore 64",                   { "d64", "d71", "d81", "g64", "t64", "tap", "prg", "crt", "m3u", "zip" } },
	{ "C128", "Commodore 128",                 { "d64", "d71", "d81", "g64", "t64", "tap", "prg", "crt", "m3u", "zip" } },
	{ "Amiga", "Commodore Amiga",              { "adf", "adz", "dms", "fdi", "hdf", "hdz", "lha", "cue", "chd", "iso", "m3u", "zip" } },
	{ "MSX", "Microsoft MSX",                  { "rom", "ri", "mx1", "mx2", "dsk", "cas", "m3u" } },
	{ "MSX2", "Microsoft MSX2",               { "rom", "ri", "mx2", "dsk", "cas", "m3u" } },
	{ "ColecoVision", "ColecoVision",          { "col", "rom" } },
	{ "Arcade", "Arcade",                     { "zip", "7z" } },
	{ "NeoGeo", "SNK Neo Geo",                { "zip", "7z" } },
	{ "VB",  "Virtual Boy",                   { "vb", "vboy", "bin", "zip" } },
	/* not .bin: a disc is listed once, by its .cue */
	{ "PSX", "PlayStation",                   { "cue", "chd", "pbp", "m3u", "iso" } },
};
#define NSYS ((int)(sizeof(SYSTEMS) / sizeof(*SYSTEMS)))

static int sys;                                /* the highlighted or open system */
static int has_games[NSYS];
static int sys_top;                              /* first visible system in the compact game menu */
static int sys_sel[NSYS];                      /* each system's place in its list */
static const char *rom_root = ROM_ROOT, *art_root = ART_ROOT;
static char rom_dir[PATH_MAX], art_dir[PATH_MAX];
static struct dirent **roms;
static int nroms, rom_sel, rom_top;
static int in_list;                            /* a system's game list is open */
static int launch;                             /* start the selected game */
static int launch_failed;
static void keep_system_visible(void);

static SDL_Surface *art;                       /* full-resolution picture for the game art_for, or NULL */
static int art_for = -1, art_on;               /* art_on: present() is to lay it over its slot */

static void drop_art(void)
{
	SDL_FreeSurface(art);
	art = NULL;
	art_for = -1;
}

/* -------------------------------------------------- favorites and history */

#define KEYLEN 300                             /* "NES/Mario.nes" */
#define SAVED_MAX 500
#define HISTORY_MAX 50

typedef struct { const char *path; int max, n; char key[SAVED_MAX][KEYLEN]; } Saved;
static Saved favs = { .path = "/userdata/favorites.txt", .max = SAVED_MAX };
static Saved history = { .path = "/userdata/history.txt", .max = HISTORY_MAX };
static unsigned char list_sys[SAVED_MAX];      /* the system of each game in a saved list */

static int saved_page(void) { return page == E_FAVS || page == E_HISTORY; }
static int sys_of(int i) { return saved_page() ? list_sys[i] : sys; }

static void load_saved(Saved *s)
{
	char line[KEYLEN];
	FILE *f = fopen(s->path, "r");
	s->n = 0;
	if (!f) return;
	while (s->n < s->max && fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (*line) strcpy(s->key[s->n++], line);
	}
	fclose(f);
}

/* written aside and renamed, so a power cut cannot leave half a list */
static void write_saved(const Saved *s)
{
	char tmp[PATH_MAX];
	snprintf(tmp, sizeof(tmp), "%s.tmp", s->path);
	FILE *f = fopen(tmp, "w");
	int ok = f != NULL;
	if (f) {
		for (int i = 0; i < s->n; i++) fprintf(f, "%s\n", s->key[i]);
		ok = !fflush(f) && !fsync(fileno(f));
		ok = !fclose(f) && ok;
	}
	if (!ok || rename(tmp, s->path)) fprintf(stderr, "xenon-ui: could not save %s\n", s->path);
}

static int find_saved(const Saved *s, const char *key)
{
	for (int i = 0; i < s->n; i++)
		if (!strcmp(s->key[i], key)) return i;
	return -1;
}

static void remove_saved(Saved *s, int i)
{
	memmove(s->key[i], s->key[i + 1], (size_t)(--s->n - i) * KEYLEN);
}

/* to the front; the oldest drops off a full list */
static void add_saved(Saved *s, const char *key)
{
	int i = find_saved(s, key);
	if (i >= 0) remove_saved(s, i);
	if (s->n == s->max) s->n--;
	memmove(s->key[1], s->key[0], (size_t)s->n++ * KEYLEN);
	snprintf(s->key[0], KEYLEN, "%s", key);
}

static void game_key(char *key, int i)
{
	snprintf(key, KEYLEN, "%s/%s", SYSTEMS[sys_of(i)].dir, roms[i]->d_name);
}

static void free_roms(void)
{
	drop_art();
	for (int i = 0; i < nroms; i++) free(roms[i]);
	free(roms);
	roms = NULL;
	nroms = 0;
}

static int by_title(const void *a, const void *b)
{
	return strcasecmp(strchr(a, '/') ? strchr(a, '/') + 1 : a, strchr(b, '/') ? strchr(b, '/') + 1 : b);
}

/* Fills the game list from the open page's file: favorites by name, history newest
 * first. A game missing from the card is left out, but stays in the file. */
static void show_saved(void)
{
	Saved *s = page == E_FAVS ? &favs : &history;
	free_roms();
	load_saved(&favs);                      /* history shows the stars too */
	load_saved(s);
	if (page == E_FAVS) qsort(s->key, (size_t)s->n, KEYLEN, by_title);
	roms = calloc(SAVED_MAX, sizeof(*roms));
	for (int i = 0; roms && i < s->n; i++) {
		char path[PATH_MAX];
		const char *name = strchr(s->key[i], '/');
		if (!name) continue;
		int len = (int)(name++ - s->key[i]), in = 0;
		while (in < NSYS && ((int)strlen(SYSTEMS[in].dir) != len || strncmp(SYSTEMS[in].dir, s->key[i], len))) in++;
		snprintf(path, sizeof(path), "%s/%s", rom_root, s->key[i]);
		if (in == NSYS || access(path, F_OK)) continue;
		struct dirent *e = calloc(1, sizeof(*e));
		if (!e) break;
		snprintf(e->d_name, sizeof(e->d_name), "%s", name);
		list_sys[nroms] = (unsigned char)in;
		roms[nroms++] = e;
	}
	if (rom_sel >= nroms) rom_sel = nroms ? nroms - 1 : 0;
}

static void toggle_favorite(void)
{
	char key[KEYLEN];
	if (!nroms) return;
	game_key(key, rom_sel);
	load_saved(&favs);
	int i = find_saved(&favs, key);
	if (i >= 0) remove_saved(&favs, i);
	else if (favs.n < favs.max) add_saved(&favs, key);
	write_saved(&favs);
	if (page == E_FAVS) show_saved();       /* it leaves the list at once */
}

/* Shrinks (or grows) the picture to fit the art box, averaging so it stays clean. */
static SDL_Surface *fit_art(const unsigned char *src, int sw, int sh)
{
	int art_w = ART_BOX, art_h = (int)((long long)sh * ART_BOX / sw);
	if (art_h > ART_BOX) { art_h = ART_BOX; art_w = (int)((long long)sw * ART_BOX / sh); }
	if (art_w < 1) art_w = 1;
	if (art_h < 1) art_h = 1;
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, art_w, art_h, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!s) return NULL;
	for (int y = 0; y < art_h; y++)
		for (int x = 0; x < art_w; x++) {
			int x0 = x * sw / art_w, x1 = (x + 1) * sw / art_w;
			int y0 = y * sh / art_h, y1 = (y + 1) * sh / art_h;
			unsigned long long r = 0, g = 0, b = 0, a = 0, n = 0;
			if (x1 == x0) x1++;
			if (y1 == y0) y1++;
			for (int j = y0; j < y1; j++)
				for (int i = x0; i < x1; i++, n++) {
					const unsigned char *p = src + ((size_t)j * sw + i) * 4;
					r += p[0] * p[3]; g += p[1] * p[3]; b += p[2] * p[3]; a += p[3];
				}
			Uint32 *d = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch) + x;
			*d = a ? (Uint32)(a / n) << 24 | (Uint32)(r / a) << 16 | (Uint32)(g / a) << 8 | (Uint32)(b / a) : 0;
		}
	return s;
}

/* Looks for "Mario.nes.png", then "Mario.png", in each format. */
static void load_art(void)
{
	static const char *const ext[] = { "png", "jpg", "jpeg", "bmp", "gif", "tga" };
	if (art_for == rom_sel) return;
	drop_art();
	art_for = rom_sel;
	if (!nroms) return;
	const char *rom = roms[rom_sel]->d_name, *dot = strrchr(rom, '.');
	for (int whole = 1; whole >= 0; whole--)
		for (size_t i = 0; i < sizeof(ext) / sizeof(*ext); i++) {
			char path[PATH_MAX];
			int w, h, n;
			snprintf(path, sizeof(path), "%s/%s/%.*s.%s", art_root, SYSTEMS[sys_of(rom_sel)].dir,
				 (int)(whole ? strlen(rom) : (size_t)(dot - rom)), rom, ext[i]);
			/* a huge picture would use up the memory */
			if (!stbi_info(path, &w, &h, &n) || (long long)w * h > 4096 * 4096) continue;
			unsigned char *px = stbi_load(path, &w, &h, &n, 4);
			if (!px) continue;
			art = fit_art(px, w, h);
			stbi_image_free(px);
			return;
		}
}

static int is_rom(const struct dirent *e)
{
	const char *dot = strrchr(e->d_name, '.');
	if (e->d_name[0] == '.' || !dot) return 0;     /* also skips macOS "._" files */
	/* BIOS sets may sit beside the games, but are not games */
	if (!strcmp(SYSTEMS[sys].dir, "NeoGeo") || !strcmp(SYSTEMS[sys].dir, "Arcade")) {
		static const char *const bios[] = { "neogeo", "pgm", "skns", "decocass", "isgsm",
		                                    "midssio", "nmk004", "ym2608", "cchip" };
		for (size_t i = 0; i < sizeof(bios) / sizeof(*bios); i++)
			if ((size_t)(dot - e->d_name) == strlen(bios[i]) &&
			    !strncasecmp(e->d_name, bios[i], strlen(bios[i]))) return 0;
	}
	for (int i = 0; i < 16 && SYSTEMS[sys].ext[i]; i++)
		if (!strcasecmp(dot + 1, SYSTEMS[sys].ext[i])) return 1;
	return 0;
}

static int by_name(const struct dirent **a, const struct dirent **b)
{
	return strcasecmp((*a)->d_name, (*b)->d_name);
}

/* read the folder again each time Games is opened */
static void scan_roms(void)
{
	free_roms();                            /* the files may have changed */
	snprintf(rom_dir, sizeof(rom_dir), "%s/%s", rom_root, SYSTEMS[sys].dir);
	snprintf(art_dir, sizeof(art_dir), "%s/%s", art_root, SYSTEMS[sys].dir);
	nroms = scandir(rom_dir, &roms, is_rom, by_name);
	if (nroms < 0) { nroms = 0; roms = NULL; }
	if (rom_sel >= nroms) rom_sel = nroms ? nroms - 1 : 0;
}

static void select_system(int s)
{
	if (s != sys) {
		sys_sel[sys] = rom_sel;
		sys = s;
		rom_sel = sys_sel[s];
		rom_top = 0;
	}
	scan_roms();
}

/* when Games is opened: find which systems have games and highlight one */
static void scan_systems(void)
{
	int was = sys, first = -1;
	for (sys = 0; sys < NSYS; sys++) {
		char dir[PATH_MAX];
		struct dirent **list = NULL;
		snprintf(dir, sizeof(dir), "%s/%s", rom_root, SYSTEMS[sys].dir);
		int n = scandir(dir, &list, is_rom, NULL);
		has_games[sys] = n > 0;
		if (n > 0 && first < 0) first = sys;
		for (int i = 0; i < n; i++) free(list[i]);
		free(list);
	}
	sys = was;
	select_system(has_games[was] || first < 0 ? was : first);
	sys_top = 0;
	keep_system_visible();
}

/* Keep the highlighted system inside the visible part of the game menu. */
static int systems_visible(void)
{
	const int top = 52, pitch = 22, bottom = FOOT_Y - 8;
	int n = (bottom - top) / pitch;
	return n > 0 ? n : 1;
}

static void keep_system_visible(void)
{
	int ordinal = 0, selected = -1;
	for (int s = 0; s < NSYS; s++) {
		if (!has_games[s]) continue;
		if (s == sys) selected = ordinal;
		ordinal++;
	}
	if (selected < 0) return;
	int visible = systems_visible();
	if (selected < sys_top) sys_top = selected;
	if (selected >= sys_top + visible) sys_top = selected - visible + 1;
	int max_top = ordinal > visible ? ordinal - visible : 0;
	sys_top = clampi(sys_top, 0, max_top);
}

/* to the next system up or down that has games */
static void move_system(int by)
{
	for (int s = sys + by; s >= 0 && s < NSYS; s += by)
		if (has_games[s]) { select_system(s); keep_system_visible(); return; }
}

static void move_rom(int by, int wrap)
{
	if (!nroms) return;
	rom_sel += by;
	if (wrap) rom_sel = (rom_sel + nroms) % nroms;
	else rom_sel = clampi(rom_sel, 0, nroms - 1);
	launch_failed = 0;
}

static void draw_row(int i, int y, int w, int selected)
{
	char name[160], key[KEYLEN];
	const char *s = roms[i]->d_name, *tag = SYSTEMS[sys_of(i)].dir;
	game_key(key, i);
	const char *star = page != E_FAVS && find_saved(&favs, key) >= 0 ? "\u2605 " : "";
	const char *dot = strrchr(s, '.');
	int n = dot && dot != s ? (int)(dot - s) : (int)strlen(s), pad = 5;
	int max = (w - 2 * pad - text_w(tag, 1, 0) - 8 + 1) / PXF_ADV;
	snprintf(name, sizeof(name), "%s%.*s", star, n, s);
	if (text_len(name) > max) {                    /* cut on a character boundary */
		const char *p = name;
		for (int i = 0; i < max - 2; i++) utf8_next(&p);
		snprintf(name + (p - name), sizeof(name) - (p - name), "..");
	}
	if (selected) {
		pshadow(MARGIN, y, w, ROW_H - 1, 110);
		pbox(MARGIN, y, w, ROW_H - 1, K_RED, K_REDL);
	}
	text(name, 1, selected ? K_WHITE : K_DIM, MARGIN + pad, y + 4, T_L, 255);
	text(tag, 1, selected ? K_WHITE : K_DIM, MARGIN + w - pad, y + 4, T_R, 255);
}

/* the framed cover with the game's name and system under it */
static void draw_preview(void)
{
	int px = PANEL_X, py = LIST_TOP + 2, max = PANEL_W / PXF_ADV;
	load_art();
	pshadow(px, py, PANEL_W, PANEL_W, 130);
	pbox(px, py, PANEL_W, PANEL_W, K_PANEL, K_REDL);
	art_on = art != NULL;

	/* the name on up to two lines */
	const char *s = roms[rom_sel]->d_name, *dot = strrchr(s, '.');
	char name[160];
	int ty = py + PANEL_W + 6;
	snprintf(name, sizeof(name), "%.*s", dot ? (int)(dot - s) : (int)strlen(s), s);
	const char *p = name;
	for (int line = 0; line < 2 && *p; line++, ty += 10) {
		const char *end = p;
		for (int i = 0; i < max && *end; i++) utf8_next(&end);
		if (*end && line == 0) {                       /* break at a space */
			const char *sp = end;
			while (sp > p && *sp != ' ') sp--;
			if (sp > p) end = sp;
		}
		char part[160];
		snprintf(part, sizeof(part), "%.*s", (int)(end - p), p);
		text(part, 1, K_WHITE, px + PANEL_W / 2, ty, T_C, 255);
		p = end + (*end == ' ');
	}
	text(SYSTEMS[sys_of(rom_sel)].dir, 1, K_DIM, px + PANEL_W / 2, ty + 3, T_C, 255);
}

/* A bar in the right margin showing which part of a list is in view. It is
 * only drawn when the list is too long for the screen. */
static void scroll_bar(int top, int shown, int total)
{
	const int y = 52, h = FOOT_Y - 52 - 8;
	if (total <= shown) return;
	int th = h * shown / total;
	if (th < 6) th = 6;                           /* still visible on long lists */
	rect(LW - 5, y, 2, h, K_REDM);
	rect(LW - 5, y + (h - th) * top / (total - shown), 2, th, K_WHITE);
}

static void draw_games(void)
{
	if (!in_list && !saved_page()) {
		text("Games", 2, K_WHITE, LW / 2, 26, T_C | T_BOLD, 255);
		int y = 52, ordinal = 0, drawn = 0;
		int visible = systems_visible();
		for (int s = 0; s < NSYS && drawn < visible; s++) {
			if (!has_games[s]) continue;
			if (ordinal++ < sys_top) continue;
			pbox(MARGIN, y, LW - 2 * MARGIN, 18, s == sys ? K_RED : K_PANEL, s == sys ? K_WHITE : K_REDM);
			text(SYSTEMS[s].name, 1, s == sys ? K_WHITE : K_DIM, LW / 2, y + 5, T_C, 255);
			y += 22;
			drawn++;
		}
		int count = 0;
		for (int s = 0; s < NSYS; s++) {
			if (!has_games[s]) continue;
			count++;
		}
		scroll_bar(sys_top, visible, count);
		if (y == 52) {
			text("No games yet", 1, K_DIM, LW / 2, 100, T_C, 255);
			text("Put roms in the SHARE:/Roms folders", 1, K_DIM, LW / 2, 118, T_C, 255);
		}
		return;
	}
	if (rom_sel < rom_top) rom_top = rom_sel;
	if (rom_sel >= rom_top + ROWS) rom_top = rom_sel - ROWS + 1;
	for (int i = rom_top; i < nroms && i < rom_top + ROWS; i++)
		draw_row(i, LIST_TOP + (i - rom_top) * ROW_H, PANEL_X - MARGIN - 8, i == rom_sel);
	scroll_bar(rom_top, ROWS, nroms);
	if (nroms) draw_preview();
	else if (page == E_FAVS) {
		text("No favorites yet", 1, K_DIM, LW / 2, 100, T_C, 255);
		text("Press Y on a game to add it", 1, K_DIM, LW / 2, 118, T_C, 255);
	} else if (page == E_HISTORY)
		text("No games played yet", 1, K_DIM, LW / 2, 100, T_C, 255);
	if (launch_failed)
		text("Could not start that game", 1, K_REDL, LW / 2, FOOT_Y - 17, T_C, 255);
}

static void draw_apps(void)
{
	text(MAIN_LABEL[E_APPS], 2, K_WHITE, LW / 2, 26, T_C | T_BOLD, 255);
	pbox(MARGIN, 52, LW - 2 * MARGIN, 18, K_RED, K_WHITE);
	text("RetroArch", 1, K_WHITE, LW / 2, 57, T_C, 255);
	if (launch_failed)
		text("Could not start RetroArch", 1, K_REDL, LW / 2, FOOT_Y - 17, T_C, 255);
}

static void draw_page(void);
static int info_open(void);

static void draw_confirm(void)
{
	static const Hint h[] = { { "A", "Yes" }, { "B", "No" } };
	char q[32];
	rect_a(0, 0, LW, LH, K_BLACK, 170);
	pshadow(60, 80, 200, 70, 150);
	pbox(60, 80, 200, 70, K_PANEL, K_REDL);
	snprintf(q, sizeof(q), "%s?", MAIN_LABEL[confirm]);
	text(q, 2, K_WHITE, LW / 2, 93, T_C | T_BOLD, 255);
	draw_hints(h, 2, LW / 2 - 35, 125);
}

static void draw_frame(float dt, float t, Uint32 now)
{
	static const Hint h[] = { { "A", "Select" } };
	static const Hint back[] = { { "B", "Back" } };
	int list = saved_page() || (page == E_GAMES && in_list);
	art_on = 0;
	draw_background(dt, t);
	draw_header(saved_page() ? MAIN_LABEL[page] : list ? SYSTEMS[sys].dir : "GallaOS", !list);
	if (page == E_GAMES || saved_page()) {
		static const Hint pick[] = { { "A", "Select" }, { "B", "Back" } };
		draw_games();
		if (!list) draw_footer(pick, 2);
		else if (!nroms) draw_footer(back, 1);
		else {
			char key[KEYLEN];
			game_key(key, rom_sel);
			const Hint open[] = { { "A", "Open" }, { "B", "Back" },
					      { "Y", find_saved(&favs, key) >= 0 ? "Unfavorite" : "Favorite" } };
			draw_footer(open, 3);
		}
	} else if (page == E_APPS) {
		static const Hint app[] = { { "A", "Open" }, { "B", "Back" } };
		draw_apps();
		draw_footer(app, 2);
	} else if (page >= 0) {
		static const Hint set[] = { { "A", "Select" }, { "B", "Back" } };
		draw_page();
		if (info_open()) draw_footer(back, 1);
		else draw_footer(set, 2);
	} else {
		draw_main(dt, now);
		draw_footer(h, 1);
	}
	if (confirm >= 0) draw_confirm();
}

/* ---------------------------------------------------------- framebuffer */

/* Lays the cover over its slot at the panel's own resolution, turned like the rest. */
static void overlay_art(void)
{
	int uw = (rot & 1) ? fb_h : fb_w, uh = (rot & 1) ? fb_w : fb_h;
	int sc = uw / LW < uh / LH ? uw / LW : uh / LH;
	Uint32 *dst = (Uint32 *)fb_shadow;
	if (sc < 1) return;
	int aw = art->w * sc / ART_SCALE, ah = art->h * sc / ART_SCALE;
	int ox = (uw - LW * sc) / 2 + (PANEL_X + 4) * sc + (COVER * sc - aw) / 2;
	int oy = (uh - LH * sc) / 2 + (LIST_TOP + 6) * sc + (COVER * sc - ah) / 2;
	for (int y = 0; y < ah; y++) {
		const Uint32 *row = (const Uint32 *)((const Uint8 *)art->pixels + (y * art->h / ah) * art->pitch);
		for (int x = 0; x < aw; x++) {
			Uint32 p = row[x * art->w / aw], a = p >> 24;
			int ux = ox + x, uy = oy + y, px, py;
			switch (rot) {
			case ROT_CW:  px = fb_w - 1 - uy; py = ux;            break;
			case ROT_180: px = fb_w - 1 - ux; py = fb_h - 1 - uy; break;
			case ROT_CCW: px = uy;            py = fb_h - 1 - ux; break;
			default:      px = ux;            py = uy;            break;
			}
			Uint32 *out = dst + py * (fb_stride / 4) + px;
			if (a < 255) {
				Uint32 o = *out, rb = ((p & 0xff00ff) * a + (o & 0xff00ff) * (255 - a)) >> 8;
				Uint32 g = ((p & 0x00ff00) * a + (o & 0x00ff00) * (255 - a)) >> 8;
				p = (rb & 0xff00ff) | (g & 0x00ff00);
			}
			*out = p | 0xff000000u;
		}
	}
}

static void present(void)
{
	SDL_RenderFlush(ren);
	blit_scaled(canvas->pixels, canvas->pitch / 4, fb_shadow, fb_w, fb_h, fb_stride / 4, rot);
	if (art_on && art && confirm < 0) overlay_art();     /* a dialog covers it */

	if (fb_page_flip) {
		/* Draw into the page not currently being scanned out, then switch the
		 * display at vertical blank. This prevents the old left-to-right tear
		 * caused by copying a new frame into the live framebuffer. */
		int back = fb_front_page ^ 1;
		struct fb_var_screeninfo next = fb_var;
		next.yoffset = (uint32_t)(back * fb_h);
		next.activate = FB_ACTIVATE_VBL;
		memcpy(fb_map + (size_t)back * fb_len, fb_shadow, fb_len);
		if (!ioctl(fb_fd, FBIOPAN_DISPLAY, &next)) {
			fb_front_page = back;
			fb_var.yoffset = next.yoffset;
		} else {
			/* Keep the current page intact if the driver rejects a page flip. */
			fb_page_flip = 0;
			memcpy(fb_map + (size_t)fb_front_page * fb_len, fb_shadow, fb_len);
		}
	} else {
		/* Single-page fbdev fallback: wait for vblank before updating. */
		int crtc = 0;
		(void)ioctl(fb_fd, FBIO_WAITFORVSYNC, &crtc);
		memcpy(fb_map, fb_shadow, fb_len);
	}
}

/* ---------------------------------------------------------------- input */

enum { A_NONE, A_LEFT, A_RIGHT, A_OK, A_BACK, A_UP, A_DOWN, A_VOLUP, A_VOLDOWN, A_FAV, A_POWER };

#define MAXIN 16
static int in_fd[MAXIN], stick_dir[MAXIN], stick_y[MAXIN];
/* Navigation repeats only after a deliberate 0.7-second hold. */
static int nav_held_action, nav_key_code = -1, nav_key_fd = -1;
static Uint32 nav_next_repeat;
#define NAV_HOLD_DELAY 700
#define NAV_REPEAT_MS  120

static void nav_start(int action, int fd, int code)
{
	if (action != A_LEFT && action != A_RIGHT && action != A_UP && action != A_DOWN) return;
	if (nav_held_action == action && nav_key_fd == fd && nav_key_code == code) return;
	nav_held_action = action;
	nav_key_fd = fd;
	nav_key_code = code;
	nav_next_repeat = SDL_GetTicks() + NAV_HOLD_DELAY;
}

static void nav_stop(int fd, int code)
{
	if (nav_key_fd == fd && nav_key_code == code) {
		nav_held_action = A_NONE;
		nav_key_fd = nav_key_code = -1;
	}
}

static void scan_input(void)
{
	for (int i = 0; i < MAXIN; i++) {
		char p[32];
		if (in_fd[i] >= 0) continue;
		snprintf(p, sizeof(p), "/dev/input/event%d", i);
		in_fd[i] = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	}
}

static int code_to_action(int code)
{
	switch (code) {
	case BTN_DPAD_UP:    case KEY_UP:    return A_UP;
	case BTN_DPAD_DOWN:  case KEY_DOWN:  return A_DOWN;
	case BTN_DPAD_LEFT:  case KEY_LEFT:  return A_LEFT;
	case BTN_DPAD_RIGHT: case KEY_RIGHT: return A_RIGHT;
	case BTN_EAST:  case BTN_START: case KEY_ENTER: return A_OK;      /* A */
	case BTN_SOUTH: case KEY_ESC:   return A_BACK;                    /* B */
	case BTN_WEST:  return A_FAV;                                     /* Y */
	case KEY_POWER: return A_POWER; /* confirmed by the system power flow */
	case KEY_VOLUMEUP:   return A_VOLUP;
	case KEY_VOLUMEDOWN: return A_VOLDOWN;
	default: return A_NONE;
	}
}

/* Menu held turns d-pad up and down into the volume buttons */
static int with_menu(int code, int menu)
{
	if (menu && code == BTN_DPAD_UP)   return KEY_VOLUMEUP;
	if (menu && code == BTN_DPAD_DOWN) return KEY_VOLUMEDOWN;
	return code;
}

static int menu_down(int fd)
{
	unsigned char k[KEY_MAX / 8 + 1] = { 0 };
	return ioctl(fd, EVIOCGKEY(sizeof(k)), k) >= 0 && (k[BTN_MODE / 8] >> (BTN_MODE % 8) & 1);
}

static int poll_input(void)
{
	struct input_event ev;
	for (int i = 0; i < MAXIN; i++) {
		if (in_fd[i] < 0) continue;
		ssize_t n;
		while ((n = read(in_fd[i], &ev, sizeof(ev))) == (ssize_t)sizeof(ev)) {
			if (ev.type == EV_KEY) {
				int a = code_to_action(with_menu(ev.code, menu_down(in_fd[i])));
				if (ev.value == 0) {
					nav_stop(i, ev.code);
					continue;
				}
				/* Ignore kernel key-repeat events; our own repeat starts after 0.7s. */
				if (ev.value != 1) continue;
				if (ev.code < BTN_MISC)
					fprintf(stderr, "xenon-ui: key %d from event%d\n", ev.code, i);
				if (a >= A_LEFT && a <= A_DOWN) nav_start(a, i, ev.code);
				if (a) return a;
			} else if (ev.type == EV_ABS && (ev.code == ABS_X || ev.code == ABS_Y)) { /* analog stick */
				struct input_absinfo ai;
				if (ioctl(in_fd[i], EVIOCGABS(ev.code), &ai) || ai.maximum <= ai.minimum) continue;
				int mid = (ai.maximum + ai.minimum) / 2, th = (ai.maximum - ai.minimum) / 4;
				int d = ev.value < mid - th ? -1 : ev.value > mid + th ? 1 : 0;
				int *held = ev.code == ABS_X ? &stick_dir[i] : &stick_y[i];
				if (d == *held) continue;
				*held = d;
				if (d) {
					int a = ev.code == ABS_X ? (d < 0 ? A_LEFT : A_RIGHT) : (d < 0 ? A_UP : A_DOWN);
					nav_start(a, i, -2 - ev.code);
					return a;
				}
				if (nav_key_fd == i && nav_key_code == -2 - ev.code) {
					nav_held_action = A_NONE;
					nav_key_fd = nav_key_code = -1;
				}
			}
		}
		if (n < 0 && errno == ENODEV) {
			if (nav_key_fd == i) { nav_held_action = A_NONE; nav_key_fd = nav_key_code = -1; }
			close(in_fd[i]); in_fd[i] = -1;
		}
	}
	Uint32 now = SDL_GetTicks();
	if (nav_held_action && (Sint32)(now - nav_next_repeat) >= 0) {
		nav_next_repeat = now + NAV_REPEAT_MS;
		return nav_held_action;
	}
	return A_NONE;
}

/* Returns 1 if the action was a volume button. volumed changes the volume; the
 * launcher only keeps Menu + d-pad from also moving the menu. */
static int volume_key(int a)
{
	return a == A_VOLUP || a == A_VOLDOWN;
}

/* Idle dimming and automatic suspend are system services. Xenon only edits
 * their persisted policy; galla-powerd observes input system-wide. */
/* ------------------------------------------------------------- settings */

/* Settings navigation state.  Keep these in the frontend; hardware policy is
 * applied by the dedicated galla-displayd/galla-powerd services. */
enum { G_GENERAL, G_CUSTOM, G_INFO, NGROUP };
static const char *const GROUP_LABEL[NGROUP] = {
    "General Settings", "Customizability", "Information"
};
#define INFO_SHOWN 7
static const char *const INFO_LABEL[] = {
    "Device", "Kernel", "Buildroot", "Processor", "Memory",
    "Temperature", "Display", "GallaOS", "Build ID"
};
#define NINFO ((int)(sizeof(INFO_LABEL) / sizeof(INFO_LABEL[0])))
static int group = -1, group_sel, info_sel, info_top;
static const char *led_file = "/userdata/leds"; /* shared with galla-displayd */
static const char *os_release = "/etc/os-release";
static char buildroot_ver[32] = "Unknown";

/* LED preferences are UI-owned data; galla-displayd applies them to hardware. */
static int leds_on = 1;
enum { M_RAINBOW, M_SOLID, M_BLINK, M_BREATHE, NMODE };
static const char *const MODE_LABEL[NMODE] = { "Rainbow", "Solid color", "Blinking", "Breathing" };
static const struct { const char *name; unsigned rgb; } LED_COLORS[] = {
	{ "Red", 0xff0000 },  { "Green", 0x00ff00 }, { "Blue", 0x0000ff },  { "Yellow", 0xffff00 },
	{ "Cyan", 0x00ffff }, { "Magenta", 0xff00ff }, { "White", 0xffffff },
};
#define NLED ((int)(sizeof(LED_COLORS) / sizeof(*LED_COLORS)))
static int led_mode, led_color;
static int led_bright = 100;
static int set_row;

#define POWER_SETTINGS_FILE "/userdata/power-settings"
static const int timeout_values[] = { 0, 15, 30, 60, 120, 300, 600, 900, 1800 };
static const char *const timeout_labels[] = { "Never", "15 seconds", "30 seconds", "1 minute", "2 minutes", "5 minutes", "10 minutes", "15 minutes", "30 minutes" };
#define N_TIMEOUTS ((int)(sizeof(timeout_values) / sizeof(timeout_values[0])))
static int dim_timeout = 30;
static int suspend_timeout = 300;

static int timeout_index(int seconds)
{
	for (int i = 0; i < N_TIMEOUTS; i++) if (timeout_values[i] == seconds) return i;
	return 2;
}

static void load_power_settings(void)
{
	FILE *f = fopen(POWER_SETTINGS_FILE, "r");
	int dim = 30, suspend = 300;
	if (f) { if (fscanf(f, "%d %d", &dim, &suspend) < 1) dim = 30; fclose(f); }
	dim_timeout = timeout_values[timeout_index(dim)];
	suspend_timeout = timeout_values[timeout_index(suspend)];
}

static void save_power_settings(void)
{
	FILE *f = fopen(POWER_SETTINGS_FILE, "w");
	if (!f) return;
	fprintf(f, "%d %d\n", dim_timeout, suspend_timeout);
	fclose(f);
}

/* Date and time are adjusted in Xenon as a frontend action; the privileged
 * rootfs helper applies the validated timestamp and updates the RTC if present. */
static void adjust_system_clock(int row, int direction)
{
	time_t now = time(NULL);
	struct tm local;
	char date[16], clock_text[16], command[128];
	if (!localtime_r(&now, &local)) return;
	if (row == 4) local.tm_mday += direction; /* Date: one calendar day */
	else local.tm_min += direction;           /* Time: one minute */
	local.tm_isdst = -1;
	now = mktime(&local);
	if (now == (time_t)-1 || !localtime_r(&now, &local)) return;
	if (!strftime(date, sizeof(date), "%Y-%m-%d", &local) ||
	    !strftime(clock_text, sizeof(clock_text), "%H:%M:%S", &local)) return;
	int n = snprintf(command, sizeof(command), "/usr/sbin/galla-setdatetime %s %s", date, clock_text);
	if (n <= 0 || (size_t)n >= sizeof(command)) return;
	int status = system(command);
	if (status != 0) fprintf(stderr, "galla-setdatetime failed (status %d)\n", status);
}

static void current_date_label(char *out, size_t size)
{
	time_t now = time(NULL); struct tm local;
	if (!localtime_r(&now, &local) || !strftime(out, size, "%a %d %b %Y", &local))
		snprintf(out, size, "Unavailable");
}

static void current_time_label(char *out, size_t size)
{
	time_t now = time(NULL); struct tm local;
	if (!localtime_r(&now, &local) || !strftime(out, size, clock_format(), &local))
		snprintf(out, size, "Unavailable");
}

/* The file holds: on, mode, colour, brightness. Older ones hold fewer. */
static void load_leds(void)
{
	int on = 1, mode = M_RAINBOW, color = 0, bright = 100;
	FILE *f = fopen(led_file, "r");
	if (!f) { leds_on = 0; return; }             /* never changed: off, to save power */
	if (fscanf(f, "%d %d %d %d", &on, &mode, &color, &bright) < 1) on = 1;
	fclose(f);
	leds_on = on != 0;
	led_mode = mode >= 0 && mode < NMODE ? mode : M_RAINBOW;
	led_color = color >= 0 && color < NLED ? color : 0;
	led_bright = bright >= 10 && bright <= 100 && bright % 10 == 0 ? bright : 100;
}

static void save_leds(void)
{
	FILE *f = fopen(led_file, "w");
	if (!f) return;
	fprintf(f, "%d %d %d %d\n", leds_on, led_mode, led_color, led_bright);
	fclose(f);
}

/* Buildroot records its own release as VERSION_ID. */
static void load_buildroot_version(void)
{
	char line[128];
	FILE *f = fopen(os_release, "r");
	snprintf(buildroot_ver, sizeof(buildroot_ver), "Unknown");
	while (f && fgets(line, sizeof(line), f))
		if (!strncmp(line, "VERSION_ID=", 11)) {
			char *v = line + 11 + (line[11] == '"');
			v[strcspn(v, "\"\n")] = 0;
			snprintf(buildroot_ver, sizeof(buildroot_ver), "%s", v);
		}
	if (f) fclose(f);
}

/* The time zone is TZ for this program and whatever it starts (RetroArch, so
 * save dates match). zone.tab is tzdata's list of zones by place; UTC is added. */
static const char *tz_tab = "/usr/share/zoneinfo/zone.tab";
static const char *tz_file = "/userdata/timezone";
#define TZ_MAX 600
#define TZ_LEN 48
static char tz_list[TZ_MAX][TZ_LEN];
static char tz_name[TZ_LEN] = "UTC";
static int tz_count, tz_open, tz_sel, tz_top;

static void tz_apply(void)
{
	char v[TZ_LEN + 1];
	snprintf(v, sizeof(v), ":%s", tz_name);
	setenv("TZ", v, 1);
	tzset();
}

static void load_tz(void)
{
	FILE *f = fopen(tz_file, "r");
	if (f) {
		if (fscanf(f, "%47s", tz_name) != 1) strcpy(tz_name, "UTC");
		fclose(f);
	}
	tz_apply();
}

static void save_tz(void)
{
	FILE *f = fopen(tz_file, "w");
	if (!f) return;
	fprintf(f, "%s\n", tz_name);
	fclose(f);
}

static int tz_cmp(const void *a, const void *b) { return strcmp(a, b); }

static void tz_show(void)                       /* keep the highlight on screen */
{
	if (tz_sel < tz_top) tz_top = tz_sel;
	if (tz_sel >= tz_top + INFO_SHOWN) tz_top = tz_sel - INFO_SHOWN + 1;
}

static void tz_picker(void)
{
	char line[256];
	FILE *f = fopen(tz_tab, "r");
	strcpy(tz_list[0], "UTC");
	tz_count = 1;
	while (f && tz_count < TZ_MAX && fgets(line, sizeof(line), f))
		if (line[0] != '#' && sscanf(line, "%*s %*s %47s", tz_list[tz_count]) == 1) tz_count++;
	if (f) fclose(f);
	qsort(tz_list, tz_count, TZ_LEN, tz_cmp);
	tz_sel = 0;
	for (int i = 0; i < tz_count; i++)
		if (!strcmp(tz_list[i], tz_name)) tz_sel = i;
	tz_top = clampi(tz_sel - INFO_SHOWN / 2, 0, tz_count > INFO_SHOWN ? tz_count - INFO_SHOWN : 0);
	tz_open = 1;
}

/* the part before the first slash, e.g. "Europe/" */
static int same_region(int a, int b)
{
	return !strncmp(tz_list[a], tz_list[b], strcspn(tz_list[a], "/") + 1);
}

static void tz_key(int a)
{
	if (a == A_UP && tz_sel > 0) tz_sel--;
	if (a == A_DOWN && tz_sel < tz_count - 1) tz_sel++;
	if (a == A_RIGHT) {                         /* next region */
		int i = tz_sel;
		while (i < tz_count - 1 && same_region(i, tz_sel)) i++;
		tz_sel = i;
	}
	if (a == A_LEFT) {                          /* start of this region, then the one before */
		if (tz_sel > 0 && !same_region(tz_sel - 1, tz_sel)) tz_sel--;
		while (tz_sel > 0 && same_region(tz_sel - 1, tz_sel)) tz_sel--;
	}
	tz_show();
	if (a == A_OK) {
		strcpy(tz_name, tz_list[tz_sel]);
		tz_apply();
		save_tz();
	}
	if (a == A_OK || a == A_BACK) tz_open = 0;
}

static const char *tz_label(const char *zone)
{
	static char out[TZ_LEN];
	snprintf(out, sizeof(out), "%s", zone);
	for (char *p = out; *p; p++)
		if (*p == '_') *p = ' ';
	return out;
}

static void settings_key(int a)
{
	if (group < 0) {
		if (a == A_UP && group_sel > 0) group_sel--;
		if (a == A_DOWN && group_sel < NGROUP - 1) group_sel++;
		if (a == A_OK) {
			group = group_sel;
			set_row = info_sel = info_top = tz_open = 0;
			if (group == G_INFO) load_buildroot_version();
		}
		if (a == A_BACK) page = -1;
		return;
	}
	if (tz_open) { tz_key(a); return; }
	if (a == A_BACK) group = -1;
	if (group == G_INFO) {
		if (a == A_UP && info_sel > 0) info_sel--;
		if (a == A_DOWN && info_sel < NINFO - 1) info_sel++;
		/* scroll just far enough to keep the highlight on screen */
		if (info_sel < info_top) info_top = info_sel;
		if (info_sel >= info_top + INFO_SHOWN) info_top = info_sel - INFO_SHOWN + 1;
	}
	if (group == G_GENERAL) {                   /* timezone, LEDs, idle dim, auto suspend, date and time */
		if (a == A_UP && set_row > 0) set_row--;
		if (a == A_DOWN && set_row < 5) set_row++;
		if (set_row == 0 && a == A_OK) { tz_picker(); return; }
		if (set_row == 1 && (a == A_OK || a == A_LEFT || a == A_RIGHT)) {
			leds_on = !leds_on;
			save_leds();
			return;
		}
		if (set_row == 2 || set_row == 3) {
			int d = a == A_RIGHT || a == A_OK ? 1 : a == A_LEFT ? -1 : 0;
			if (!d) return;
			int *value = set_row == 2 ? &dim_timeout : &suspend_timeout;
			int idx = (timeout_index(*value) + N_TIMEOUTS + d) % N_TIMEOUTS;
			*value = timeout_values[idx];
			save_power_settings();
			return;
		}
		if (set_row == 4 || set_row == 5) {
			int d = a == A_RIGHT || a == A_OK ? 1 : a == A_LEFT ? -1 : 0;
			if (d) adjust_system_clock(set_row, d);
		}
	}
	if (group == G_CUSTOM) {
		int d = a == A_RIGHT || a == A_OK ? 1 : a == A_LEFT ? -1 : 0;
		int last_row = led_mode == M_RAINBOW ? 3 : 4;   /* clock format is last */
		if (a == A_UP && set_row > 0) set_row--;
		if (a == A_DOWN && set_row < last_row) set_row++;
		if (!d) return;
		if (set_row == last_row) {
			clock_24h = !clock_24h;
			save_clock_format();
		} else if (set_row == 0) {
			color_scheme = (color_scheme + NSCHEME + d) % NSCHEME;
			apply_color_scheme();
			bake_bg();
			bake_icons();
			save_color_scheme();
		} else if (set_row == 1) {
			led_mode = (led_mode + NMODE + d) % NMODE;
			if (led_mode == M_RAINBOW && set_row > 2) set_row = 2;
			save_leds();
		} else if (set_row == 2 && led_mode != M_RAINBOW) {
			led_color = (led_color + NLED + d) % NLED;
			save_leds();
		} else {
			led_bright = (led_bright / 10 - 1 + 10 + d) % 10 * 10 + 10;
			save_leds();
		}
	}
}

/* a row as in the system list: a name in the middle, or a name and its value */
static void setting_row(int i, int count, const char *label, const char *value, int selected)
{
	/* Keep every settings screen compact and consistent.  A fixed 22px pitch
	 * matches the Information page's row density without stretching short
	 * pages (such as the three-item Settings menu) across the whole screen. */
	(void)count;
	const int first_y = 52;
	const int row_h = 18;
	const int pitch = 22;
	int y = first_y + i * pitch;
	Col c = selected ? K_WHITE : K_DIM;
	pbox(MARGIN, y, LW - 2 * MARGIN, 18, selected ? K_RED : K_PANEL, selected ? K_WHITE : K_REDM);
	if (!value) { text(label, 1, c, LW / 2, y + 5, T_C, 255); return; }
	text(label, 1, c, MARGIN + 8, y + 5, T_L, 255);
	text(value, 1, c, LW - MARGIN - 8, y + 5, T_R, 255);
}

static int info_open(void) { return page == E_SETTINGS && group == G_INFO; }

/* "used / total MB" from /proc/meminfo, read at most once a second */
static const char *memory_text(void)
{
	static char out[48] = "Unknown";
	static Uint32 next;
	Uint32 now = SDL_GetTicks();
	if (now < next) return out;
	next = now + 1000;
	FILE *f = fopen("/proc/meminfo", "r");
	if (!f) return out;
	char line[128];
	long total = 0, avail = -1;
	while (fgets(line, sizeof(line), f)) {
		sscanf(line, "MemTotal: %ld", &total);
		sscanf(line, "MemAvailable: %ld", &avail);
	}
	fclose(f);
	if (total > 0 && avail >= 0)
		snprintf(out, sizeof(out), "%ld / %ld MB", (total - avail) / 1024, total / 1024);
	return out;
}

/* The zone the device tree calls cpu-thermal, read at most once a second.
 * The pixel font is ASCII only, so no degree sign. */
static const char *thermal_dir = "/sys/class/thermal";
static const char *temperature_text(void)
{
	static char out[32] = "Unknown";
	static Uint32 next;
	Uint32 now = SDL_GetTicks();
	if (now < next) return out;
	next = now + 1000;
	snprintf(out, sizeof(out), "Unknown");
	for (int i = 0; i < 8; i++) {
		char path[PATH_MAX], buf[32];
		snprintf(path, sizeof(path), "%s/thermal_zone%d/type", thermal_dir, i);
		if (read_file(path, buf, sizeof(buf)) || strncmp(buf, "cpu", 3)) continue;
		snprintf(path, sizeof(path), "%s/thermal_zone%d/temp", thermal_dir, i);
		if (!read_file(path, buf, sizeof(buf)))     /* millidegrees */
			snprintf(out, sizeof(out), "%d C", (atoi(buf) + 500) / 1000);
		break;
	}
	return out;
}

/* The diagonal is fixed; the resolution comes from the framebuffer, turned to
 * match how the device is held. */
static const char *screen_text(void)
{
	static char out[48];
	snprintf(out, sizeof(out), "4.0 in, %dx%d", (rot & 1) ? fb_h : fb_w, (rot & 1) ? fb_w : fb_h);
	return out;
}

static const char *info_value(int i)
{
	static struct utsname u;
	switch (i) {
	/* the only board built; its device tree spells it "MINILOONG Pocket1" */
	case 0: return "Miniloong Pocket 1";
	case 1: return uname(&u) ? "Unknown" : u.release;
	case 2: return buildroot_ver;
	case 3: return "Rockchip RK3566";
	case 4: return memory_text();
	case 5: return temperature_text();
	case 6: return screen_text();
	case 7: return GALLAOS_VERSION;
	case 8: return GALLAOS_BUILD_ID;
	default: return "";
	}
}

static void draw_info(void)
{
	int shown = NINFO - info_top;
	if (shown > INFO_SHOWN) shown = INFO_SHOWN;
	for (int i = 0; i < shown; i++) {
		int row = info_top + i;
		setting_row(i, shown, INFO_LABEL[row], info_value(row), row == info_sel);
	}
	scroll_bar(info_top, INFO_SHOWN, NINFO);
}

static void draw_page(void)
{
	const char *title = tz_open ? "Time Zone" :
			    group == G_GENERAL ? "General Settings" :
			    group == G_CUSTOM ? "Customizability" :
			    group == G_INFO ? "Information" : MAIN_LABEL[page];
	text(title, 2, K_WHITE, LW / 2, 26, T_C | T_BOLD, 255);
	if (group < 0) {
		for (int i = 0; i < NGROUP; i++) setting_row(i, NGROUP, GROUP_LABEL[i], NULL, i == group_sel);
	} else if (tz_open) {
		int shown = tz_count - tz_top;
		if (shown > INFO_SHOWN) shown = INFO_SHOWN;
		for (int i = 0; i < shown; i++) {
			int row = tz_top + i;
			setting_row(i, shown, tz_label(tz_list[row]), strcmp(tz_list[row], tz_name) ? "" : "Current",
				    row == tz_sel);
		}
		scroll_bar(tz_top, INFO_SHOWN, tz_count);
	} else if (group == G_GENERAL) {
		char date_label[32], time_label[24];
		current_date_label(date_label, sizeof(date_label));
		current_time_label(time_label, sizeof(time_label));
		setting_row(0, 6, "Time zone", tz_label(tz_name), set_row == 0);
		setting_row(1, 6, "Enable Joystick LEDs", leds_on ? "On" : "Off", set_row == 1);
		setting_row(2, 6, "Display idle dim", timeout_labels[timeout_index(dim_timeout)], set_row == 2);
		setting_row(3, 6, "Auto suspend", timeout_labels[timeout_index(suspend_timeout)], set_row == 3);
		setting_row(4, 6, "Date", date_label, set_row == 4);
		setting_row(5, 6, "Time", time_label, set_row == 5);
	} else if (group == G_CUSTOM) {
		int colored = led_mode != M_RAINBOW;
		int count = colored ? 5 : 4;
		char pct[8];
		snprintf(pct, sizeof(pct), "%d%%", led_bright);
		setting_row(0, count, "Color Scheme", SCHEME_NAME[color_scheme], set_row == 0);
		setting_row(1, count, "Joystick LED mode", MODE_LABEL[led_mode], set_row == 1);
		if (colored) setting_row(2, count, "LED Color", LED_COLORS[led_color].name, set_row == 2);
		setting_row(colored ? 3 : 2, count, "Brightness", pct, set_row == (colored ? 3 : 2));
		setting_row(count - 1, count, "Clock format", clock_24h ? "24-hour" : "12-hour",
			    set_row == count - 1);
		if (!leds_on)
			text("Joystick LEDs are turned off in General", 1, K_DIM, LW / 2, 52 + count * 22 + 4, T_C, 255);
	} else
		draw_info();
}

/* A plain screen saying what is happening; it stays up until something else
 * draws over it. */
static void show_message(const char *msg)
{
	rect(0, 0, LW, LH, K_BLACK);
	text(msg, 2, K_WHITE, LW / 2, LH / 2 - 8, T_C | T_BOLD, 255);
	art_on = 0;                                  /* no cover art on top of it */
	present();
}

/* returns 1 when the confirmed power action should run */
static int handle(int a)
{
	if (volume_key(a)) return 0;
	if (a == A_POWER) { confirm = E_POWEROFF; return 0; }
	if (confirm >= 0) {
		if (a == A_OK) return 1;
		if (a == A_BACK) confirm = -1;
		return 0;
	}
	if (saved_page() || (page == E_GAMES && in_list)) {
		if (a == A_UP)    move_rom(-1, 1);
		if (a == A_DOWN)  move_rom(1, 1);
		if (a == A_LEFT)  move_rom(-ROWS, 0);
		if (a == A_RIGHT) move_rom(ROWS, 0);
		if (a == A_OK && nroms) launch = 1;
		if (a == A_FAV)   toggle_favorite();
		if (a == A_BACK) {
			if (saved_page()) page = -1;
			else in_list = 0;
		}
		return 0;
	}
	if (page == E_GAMES) {
		if (!in_list) {
			if (a == A_UP)   move_system(-1);
			if (a == A_DOWN) move_system(1);
			if (a == A_OK && nroms) { in_list = 1; launch_failed = 0; }
			if (a == A_BACK) {
				sys_sel[sys] = rom_sel;   /* saved lists use rom_sel too */
				page = -1;
			}
			return 0;
		}
	}
	if (page >= 0) {
		if (page == E_SETTINGS) settings_key(a);
		else if (a == A_BACK) page = -1;
		else if (a == A_OK && page == E_APPS) launch = 1;
		return 0;
	}
	if (a == A_LEFT)  sel = (sel + NENTRY - 1) % NENTRY;
	if (a == A_RIGHT) sel = (sel + 1) % NENTRY;
	if (a == A_UP || a == A_DOWN)                  /* other row; it is one shorter */
		sel = sel >= COLS ? sel - COLS : COLS + clampi(sel, 0, NENTRY - COLS - 1);
	if (a == A_OK) {
		if (sel == E_RESTART || sel == E_POWEROFF) { confirm = sel; return 0; }
		page = sel;
		if (page == E_SETTINGS) { group = -1; group_sel = 0; return 0; }
		rom_top = launch_failed = 0;
		if (page == E_APPS) return 0;
		if (page == E_GAMES) {
			load_saved(&favs);
			rom_sel = sys_sel[sys];
			scan_systems();
		} else {
			rom_sel = 0;
			show_saved();
		}
	}
	return 0;
}

/* --------------------------------------------------------------- launch */

static const char *runner = "/usr/bin/rungame";

/* Menu + Start, read as held state so presses are not missed */
static int menu_start_held(void)
{
	int menu = 0, start = 0;
	for (int i = 0; i < MAXIN; i++) {
		unsigned char k[KEY_MAX / 8 + 1] = { 0 };
		if (in_fd[i] < 0 || ioctl(in_fd[i], EVIOCGKEY(sizeof(k)), k) < 0) continue;
		menu  |= k[BTN_MODE / 8] >> (BTN_MODE % 8) & 1;
		start |= k[BTN_START / 8] >> (BTN_START % 8) & 1;
	}
	return menu && start;
}

static int (*quit_held)(void) = menu_start_held;
static const char *game_proc = "retroarch";

/* by name, so that rungame itself lives on to tidy up */
static void signal_game(const char *sig)
{
	char cmd[96];
	snprintf(cmd, sizeof(cmd), "killall %s %s", sig, game_proc);
	if (system(cmd)) fprintf(stderr, "xenon-ui: could not run '%s'\n", cmd);
}

/* Blocks until the game, or RetroArch opened from Applications, is quit. Returns 0 if it ended normally or was force quit. */
static int run_game(void)
{
	char path[PATH_MAX];
	int status;
	/* recorded before the game runs, so it is kept even if the power goes */
	if (page == E_APPS) {                    /* no game, so nothing for History */
		snprintf(path, sizeof(path), "--menu");
	} else {
		char key[KEYLEN];
		game_key(key, rom_sel);
		load_saved(&history);
		add_saved(&history, key);
		write_saved(&history);
		snprintf(path, sizeof(path), "%s/%s", rom_root, key);
	}
	pid_t pid = fork();
	if (pid < 0) return -1;
	if (!pid) {
		/* through sh: the script's execute bit is lost in uploads from Windows */
		execl("/bin/sh", "sh", runner, path, (char *)NULL);
		_exit(127);
	}
	int forced = 0;                        /* 1: asked to quit, 2: killed */
	Uint32 since = 0;
	pid_t done;
	while ((done = waitpid(pid, &status, WNOHANG)) != pid) {
		if (done < 0 && errno != EINTR) return -1;
		if (!forced && quit_held()) {
			signal_game("-TERM");          /* lets RetroArch write its save */
			forced = 1;
			since = SDL_GetTicks();
		} else if (forced == 1 && SDL_GetTicks() - since > 2000) {
			signal_game("-KILL");          /* it is stuck */
			forced = 2;
		}
		/* buttons belong to the game and are dropped here */
		while (poll_input()) ;
		SDL_Delay(50);
	}
	/* drop presses made during the game, so they do not act on the menu */
	for (int i = 0; i < MAXIN; i++) {
		struct input_event ev;
		stick_dir[i] = stick_y[i] = 0;
		if (in_fd[i] >= 0)
			while (read(in_fd[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) ;
	}
	if (page == E_HISTORY) {                 /* the game just played is now first */
		rom_sel = rom_top = 0;
		show_saved();
	}
	return forced || (WIFEXITED(status) && !WEXITSTATUS(status)) ? 0 : -1;
}

/* ----------------------------------------------------------------- main */

static int ui_init(void)
{
	if (SDL_Init(SDL_INIT_TIMER)) return -1;
	canvas = SDL_CreateRGBSurfaceWithFormat(0, LW, LH, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!canvas || !(ren = SDL_CreateSoftwareRenderer(canvas))) return -1;
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
	bake_font();
	bake_icons();
	bake_bg();
	init_embers();
	return 0;
}

int main(void)
{
	int tty = open("/dev/tty1", O_RDWR);
	for (int i = 0; i < MAXIN; i++) in_fd[i] = -1;
	for (int i = 0; fb_open(); i++) {                     /* the display may still be probing */
		if (i == 100) { fputs("xenon-ui: no usable /dev/fb0\n", stderr); return 1; }
		usleep(100000);
	}
	load_color_scheme();
	load_clock_format();
	if (ui_init()) { fprintf(stderr, "xenon-ui: %s\n", SDL_GetError()); return 1; }
	if (tty >= 0) ioctl(tty, KDSETMODE, KD_GRAPHICS);     /* keep console text off our screen */
	splash_wait(SPLASH_STAMP);
	load_leds();
	load_tz();
	load_power_settings();

	/* no need for full speed in the menu; rungame raises it for games */

	Uint32 last = SDL_GetTicks(), rescan = 0;
	for (;;) {
		Uint32 now = SDL_GetTicks();
		int a;
		if (now >= rescan) { scan_input(); rescan = now + 2000; }
		while ((a = poll_input())) {
			if (handle(a)) {
				const char *cmd = confirm == E_RESTART ? "/sbin/reboot" : "/sbin/poweroff";
				show_message(confirm == E_RESTART ? "Restarting..." : "Powering off...");
				execl(cmd, cmd, (char *)NULL);
				confirm = -1;                                 /* only reached if exec failed */
			}
		}
		if (launch) {
			launch = 0;
			show_message(page == E_APPS ? "Starting RetroArch..." : "Starting game...");
			launch_failed = run_game() != 0;
			now = last = SDL_GetTicks();
		}
		update_battery(now);
		draw_frame((now - last) / 1000.f, now / 1000.f, now);
		present();
		last = now;
		SDL_Delay(33);
	}
}
