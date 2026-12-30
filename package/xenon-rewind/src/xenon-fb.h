/* Framebuffer access shared by the launcher and the boot logo. */
#ifndef XENON_FB_H
#define XENON_FB_H

#include <fcntl.h>
#include <stdint.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

/* 320x240 logical canvas: exactly 3x on the Pocket 1's 960x720 (4:3) screen */
#define LW 320
#define LH 240

static int read_file(const char *path, char *buf, size_t n)
{
	FILE *f = fopen(path, "r");
	size_t got;
	if (!f) return -1;
	got = fread(buf, 1, n - 1, f);
	buf[got] = 0;
	fclose(f);
	return got ? 0 : -1;
}

/* The Pocket 1 panel is a 720x960 portrait panel mounted sideways, and /dev/fb0
 * is not rotated for us, so the canvas is scaled and turned here. */
enum { ROT_0, ROT_CW, ROT_180, ROT_CCW };      /* same numbering as fbcon's rotate */

static int fb_fd = -1, fb_w, fb_h, fb_stride, rot;
static uint8_t *fb_map;
static size_t fb_len, fb_map_len;
static int fb_page_flip, fb_front_page;
static struct fb_var_screeninfo fb_var;
static uint32_t *fb_shadow;                      /* one whole screen, built in cached RAM */

static void blit_scaled(const uint32_t *src, int src_pitch, uint32_t *dst, int w, int h, int stride_px, int r)
{
	int uw = (r & 1) ? h : w, uh = (r & 1) ? w : h;      /* size as the user sees it */
	int sc = uw / LW < uh / LH ? uw / LW : uh / LH;
	if (sc < 1) return;
	int ox = (uw - LW * sc) / 2, oy = (uh - LH * sc) / 2;
	for (int y = 0; y < LH * sc; y++) {
		const uint32_t *s = src + (y / sc) * src_pitch;
		for (int x = 0; x < LW * sc; x++) {
			int ux = ox + x, uy = oy + y, px, py;
			switch (r) {
			case ROT_CW:  px = w - 1 - uy; py = ux;         break;
			case ROT_180: px = w - 1 - ux; py = h - 1 - uy; break;
			case ROT_CCW: px = uy;         py = h - 1 - ux; break;
			default:      px = ux;         py = uy;         break;
			}
			dst[py * stride_px + px] = s[x / sc];
		}
	}
}

static int fb_open(void)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	char b[2048], *p;
	fb_fd = open("/dev/fb0", O_RDWR);
	if (fb_fd < 0 || ioctl(fb_fd, FBIOGET_VSCREENINFO, &v) || ioctl(fb_fd, FBIOGET_FSCREENINFO, &f) ||
	    v.bits_per_pixel != 32)
		goto fail;
	fb_w = v.xres; fb_h = v.yres; fb_stride = f.line_length;
	fb_len = (size_t)fb_stride * fb_h;
	fb_map_len = f.smem_len > fb_len ? f.smem_len : fb_len;
	fb_map = mmap(NULL, fb_map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
	if (fb_map == MAP_FAILED) { fb_map = NULL; goto fail; }
	fb_shadow = calloc(1, fb_len);
	if (!fb_shadow) goto fail;
	fb_var = v;
	fb_front_page = v.yoffset >= v.yres ? 1 : 0;
	/* Use page flipping when the driver exposes two full scanout pages. */
	fb_page_flip = v.yres_virtual >= v.yres * 2 && fb_map_len >= fb_len * 2;
	/* follow the console's idea of "up"; galla.rotate=0..3 on the kernel command line overrides it */
	rot = fb_h > fb_w ? ROT_CCW : ROT_0;
	if (!read_file("/sys/class/graphics/fbcon/rotate", b, sizeof(b))) rot = atoi(b) & 3;
	if (!read_file("/proc/cmdline", b, sizeof(b)) && (p = strstr(b, "galla.rotate="))) rot = atoi(p + 13) & 3;
	return 0;
fail:
	if (fb_map) { munmap(fb_map, fb_map_len); fb_map = NULL; }
	if (fb_fd >= 0) close(fb_fd);
	fb_fd = -1;
	return -1;
}

/* How long the boot logo has been up, so the launcher does not cover it early. */
#define SPLASH_STAMP "/tmp/splash.time"
#define SPLASH_MS    3000

static inline long long mono_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

/* the first logo counts: a later one with a message does not restart the time */
static inline void splash_mark(const char *path)
{
	FILE *f = fopen(path, "wx");
	if (!f) return;
	fprintf(f, "%lld\n", mono_ms());
	fclose(f);
}

/* sleeps for what is left of SPLASH_MS; no stamp means no logo and no wait */
static inline void splash_wait(const char *path)
{
	long long shown, left;
	FILE *f = fopen(path, "r");
	if (!f) return;
	if (fscanf(f, "%lld", &shown) == 1) {
		left = shown + SPLASH_MS - mono_ms();
		if (left > SPLASH_MS) left = SPLASH_MS;
		if (left > 0) usleep(left * 1000);
	}
	fclose(f);
}

#endif
