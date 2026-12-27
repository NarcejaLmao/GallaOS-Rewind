/*
 * splash.c - GallaOS-Rewind boot logo. No SDL, so it starts at once.
 * usage: splash [message]
 */
#define _GNU_SOURCE
#include <linux/kd.h>

#include "xenon-pixel.h"
#include "xenon-fb.h"

#define BG    0xff080003u
#define WHITE 0xfffff4f4u
#define RED   0xffe82834u
#define DIM   0xffd8a8acu

static uint32_t canvas[LW * LH];

static void box(int x, int y, int w, int h, uint32_t c)
{
	for (int j = y; j < y + h; j++)
		for (int i = x; i < x + w; i++)
			if (i >= 0 && i < LW && j >= 0 && j < LH) canvas[j * LW + i] = c;
}

/* ASCII only, centred on the canvas */
static void centred(const char *s, int y, int sc, uint32_t c)
{
	int x = (LW - ((int)strlen(s) * PXF_ADV - 1) * sc) / 2;
	for (; *s; s++, x += PXF_ADV * sc) {
		if (*s < 32 || *s > 126) continue;
		for (int j = 0; j < PXF_H; j++)
			for (int i = 0; i < PXF_W; i++)
				if (px_font[*s - 32][j] & (0x10 >> i)) box(x + i * sc, y + j * sc, sc, sc, c);
	}
}

static void draw_logo(const char *msg)
{
	box(0, 0, LW, LH, BG);
	for (int t = 0; t < 2; t++)                      /* rewind arrows */
		for (int i = 0; i < 20; i++) {
			int h = 2 * i + 1;
			box(139 + t * 22 + i, 70 - h / 2, 1, h, RED);
		}
	centred("GallaOS", 104, 5, WHITE);
	centred("R E W I N D", 156, 2, RED);
	if (msg) centred(msg, 208, 1, DIM);
}

int main(int argc, char **argv)
{
	struct fb_var_screeninfo v;
	/* graphics mode first, so the console never paints over the logo */
	int tty = open("/dev/tty1", O_RDWR);
	if (tty >= 0) ioctl(tty, KDSETMODE, KD_GRAPHICS);

	for (int i = 0; fb_open(); i++) {                /* wait up to 10 s for the display */
		if (i == 1000) { fputs("splash: no usable /dev/fb0\n", stderr); return 1; }
		usleep(10000);
	}
	draw_logo(argc > 1 ? argv[1] : NULL);
	blit_scaled(canvas, LW, fb_shadow, fb_w, fb_h, fb_stride / 4, rot);
	memcpy(fb_map, fb_shadow, fb_len);
	/* ask for a mode set, in case the console has not switched the panel on */
	if (!ioctl(fb_fd, FBIOGET_VSCREENINFO, &v)) {
		v.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
		ioctl(fb_fd, FBIOPUT_VSCREENINFO, &v);
	}
	ioctl(fb_fd, FBIOBLANK, FB_BLANK_UNBLANK);
	splash_mark(SPLASH_STAMP);
	return 0;
}
