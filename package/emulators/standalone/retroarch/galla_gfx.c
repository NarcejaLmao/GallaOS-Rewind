/*
 * RetroArch video driver for the MiniLoong Pocket 1: software scaling straight
 * to /dev/fb0, turned to match the sideways panel. No GPU or DRM master needed.
 */
#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>

#ifdef HAVE_CONFIG_H
#include "../../config.h"
#endif
#ifdef HAVE_MENU
#include "../../menu/menu_driver.h"
#endif
#include "../video_driver.h"

#ifndef FBIO_WAITFORVSYNC
#define FBIO_WAITFORVSYNC _IOW('F', 0x20, uint32_t)
#endif

enum { ROT_0, ROT_CW, ROT_180, ROT_CCW };      /* same numbering as xenon-ui */

typedef struct
{
   int fd, w, h, stride, rot;   /* panel size; stride in pixels */
   uint32_t *map;
   size_t len;
   uint32_t *img;               /* current picture as XRGB8888 */
   size_t img_cap;
   unsigned iw, ih;
   uint32_t *menu;
   size_t menu_cap;
   unsigned mw, mh;
   bool menu_on, rgb32, nonblock;
   unsigned last_w, last_h;     /* picture rectangle drawn last time */
   /* timing since the last report, in microseconds */
   int64_t prev, wait_sum, wait_max, draw_sum, draw_max;
   unsigned frames, fails, gap[4];
   int err;
} galla_t;

static int read_text(const char *path, char *buf, size_t n)
{
   FILE *f = fopen(path, "r");
   size_t got;
   if (!f)
      return -1;
   got      = fread(buf, 1, n - 1, f);
   buf[got] = 0;
   fclose(f);
   return got ? 0 : -1;
}

static bool grow(uint32_t **buf, size_t *cap, size_t pixels)
{
   uint32_t *p;
   if (pixels <= *cap)
      return true;
   if (!(p = (uint32_t*)realloc(*buf, pixels * 4)))
      return false;
   *buf = p;
   *cap = pixels;
   return true;
}

static int64_t now_us(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

/* How evenly frames reach the screen; goes to retroarch.log */
static void galla_report(galla_t *g)
{
   if (!g->frames)
      return;
   fprintf(stderr, "galla timing: %u frames; gaps <12ms %u, 12-21ms %u, "
         "21-29ms %u, >29ms %u; vsync wait avg %lld max %lld us, "
         "%u failed (errno %d); draw avg %lld max %lld us\n",
         g->frames, g->gap[0], g->gap[1], g->gap[2], g->gap[3],
         (long long)(g->wait_sum / g->frames), (long long)g->wait_max,
         g->fails, g->err,
         (long long)(g->draw_sum / g->frames), (long long)g->draw_max);
   g->frames = g->fails = 0;
   g->wait_sum = g->wait_max = g->draw_sum = g->draw_max = 0;
   memset(g->gap, 0, sizeof(g->gap));
}

static void galla_free(void *data)
{
   galla_t *g = (galla_t*)data;
   if (!g)
      return;
   galla_report(g);
   if (g->map)
   {
      memset(g->map, 0, g->len);
      munmap(g->map, g->len);
   }
   if (g->fd >= 0)
      close(g->fd);
   free(g->img);
   free(g->menu);
   free(g);
}

static void *galla_init(const video_info_t *video,
      input_driver_t **input, void **input_data)
{
   struct fb_var_screeninfo v;
   struct fb_fix_screeninfo f;
   char b[2048], *p;
   galla_t *g = (galla_t*)calloc(1, sizeof(*g));

   if (!g)
      return NULL;
   g->rgb32 = video->rgb32;
   g->fd    = open("/dev/fb0", O_RDWR | O_CLOEXEC);
   if (     g->fd < 0
         || ioctl(g->fd, FBIOGET_VSCREENINFO, &v)
         || ioctl(g->fd, FBIOGET_FSCREENINFO, &f)
         || v.bits_per_pixel != 32)
      goto fail;
   g->w      = v.xres;
   g->h      = v.yres;
   g->stride = f.line_length / 4;
   g->len    = (size_t)f.line_length * v.yres;
   g->map    = (uint32_t*)mmap(NULL, g->len, PROT_READ | PROT_WRITE,
         MAP_SHARED, g->fd, 0);
   if (g->map == MAP_FAILED)
   {
      g->map = NULL;
      goto fail;
   }
   g->rot = g->h > g->w ? ROT_CCW : ROT_0;
   if (!read_text("/sys/class/graphics/fbcon/rotate", b, sizeof(b)))
      g->rot = atoi(b) & 3;
   if (!read_text("/proc/cmdline", b, sizeof(b)) && (p = strstr(b, "galla.rotate=")))
      g->rot = atoi(p + 13) & 3;
   memset(g->map, 0, g->len);
   {
      uint64_t total = (uint64_t)(v.xres + v.left_margin + v.right_margin + v.hsync_len)
            * (v.yres + v.upper_margin + v.lower_margin + v.vsync_len);
      fprintf(stderr, "galla video: %ux%u (virtual %ux%u), rotation %d, "
            "refresh %.2f Hz\n", v.xres, v.yres, v.xres_virtual, v.yres_virtual,
            g->rot, v.pixclock && total ? 1e12 / ((double)v.pixclock * total) : 0.0);
   }

   *input      = NULL;
   *input_data = NULL;
   return g;

fail:
   fputs("galla video: no usable /dev/fb0\n", stderr);
   galla_free(g);
   return NULL;
}

/* Scale src to dw x dh (as the player sees it), centred, and turn it. */
static void galla_draw(galla_t *g, const uint32_t *src,
      unsigned sw, unsigned sh, unsigned dw, unsigned dh)
{
   static int col[4096], row[4096];   /* panel column/row -> source offset */
   static uint32_t line[4096];        /* one panel row, built in normal memory */
   int x0 = 0, x1, last = -1;
   int turned = g->rot & 1;
   int uw     = turned ? g->h : g->w;
   int uh     = turned ? g->w : g->h;
   int ox     = (uw - (int)dw) / 2;
   int oy     = (uh - (int)dh) / 2;
   int x, y;

   if (g->w > 4096 || g->h > 4096)
      return;

   /* Which source column or line each panel column and row shows, -1 = border */
   for (x = 0; x < g->w; x++)
   {
      int u = g->rot == ROT_0 ? x : g->rot == ROT_180 ? g->w - 1 - x
            : g->rot == ROT_CCW ? x : g->w - 1 - x;
      if (turned)     /* panel column -> player's vertical */
         col[x] = (u >= oy && u < oy + (int)dh) ? (int)((u - oy) * sh / dh * sw) : -1;
      else
         col[x] = (u >= ox && u < ox + (int)dw) ? (int)((u - ox) * sw / dw) : -1;
   }
   for (y = 0; y < g->h; y++)
   {
      int u = g->rot == ROT_0 ? y : g->rot == ROT_180 ? g->h - 1 - y
            : g->rot == ROT_CCW ? g->h - 1 - y : y;
      if (turned)     /* panel row -> player's horizontal */
         row[y] = (u >= ox && u < ox + (int)dw) ? (int)((u - ox) * sw / dw) : -1;
      else
         row[y] = (u >= oy && u < oy + (int)dh) ? (int)((u - oy) * sh / dh * sw) : -1;
   }

   /* The picture is one unbroken span of each panel row */
   while (x0 < g->w && col[x0] < 0)
      x0++;
   for (x1 = x0; x1 < g->w && col[x1] >= 0; x1++) ;

   /* Scaling up repeats rows, so build each once and copy it in one go: the
    * framebuffer is slow to write a pixel at a time. */
   for (y = 0; y < g->h; y++)
   {
      if (row[y] < 0)
         continue;
      if (row[y] != last)
      {
         last = row[y];
         for (x = x0; x < x1; x++)
            line[x] = src[last + col[x]];
      }
      memcpy(g->map + (size_t)y * g->stride + x0, line + x0,
            (size_t)(x1 - x0) * 4);
   }
}

static bool galla_frame(void *data, const void *frame, unsigned width,
      unsigned height, uint64_t frame_count, unsigned pitch,
      const char *msg, video_frame_info_t *video_info)
{
   galla_t *g = (galla_t*)data;
   const uint32_t *src;
   unsigned sw, sh, dw, dh, uw, uh, x, y;
   float aspect;
   uint32_t zero = 0;
   int64_t start, synced, done;

#ifdef HAVE_MENU
   menu_driver_frame((video_info->menu_st_flags & MENU_ST_FLAG_ALIVE) != 0,
         video_info);
#endif

   /* NULL means "same picture again" */
   if (frame && width && height && grow(&g->img, &g->img_cap, (size_t)width * height))
   {
      for (y = 0; y < height; y++)
      {
         const uint8_t *line = (const uint8_t*)frame + (size_t)y * pitch;
         uint32_t *out       = g->img + (size_t)y * width;
         if (g->rgb32)
            memcpy(out, line, width * 4);
         else
            for (x = 0; x < width; x++)
            {
               uint32_t c = ((const uint16_t*)line)[x];   /* RGB565 */
               uint32_t r = c >> 11, gr = c >> 5 & 63, b = c & 31;
               out[x]     = 0xff000000u | (r << 3 | r >> 2) << 16
                  | (gr << 2 | gr >> 4) << 8 | (b << 3 | b >> 2);
            }
      }
      g->iw = width;
      g->ih = height;
   }

   if (g->menu_on && g->menu)
   {
      src    = g->menu;
      sw     = g->mw;
      sh     = g->mh;
      aspect = (float)sw / sh;
   }
   else
   {
      src    = g->img;
      sw     = g->iw;
      sh     = g->ih;
      aspect = video_driver_get_aspect_ratio();
   }
   if (!src || !sw || !sh)
      return true;
   if (aspect <= 0.0f)
      aspect = 4.0f / 3.0f;

   uw = (g->rot & 1) ? g->h : g->w;
   uh = (g->rot & 1) ? g->w : g->h;
   dh = uh;
   dw = (unsigned)(uh * aspect + 0.5f);
   if (dw > uw)
   {
      dw = uw;
      dh = (unsigned)(uw / aspect + 0.5f);
   }

   start = now_us();
   if (!g->nonblock && ioctl(g->fd, FBIO_WAITFORVSYNC, &zero))
   {
      g->fails++;
      g->err = errno;
   }
   synced = now_us();
   if (dw != g->last_w || dh != g->last_h)
   {
      memset(g->map, 0, g->len);
      g->last_w = dw;
      g->last_h = dh;
   }
   galla_draw(g, src, sw, sh, dw, dh);
   /* The kernel only passes writes on to the panel every 50 ms (20 fps) unless
    * asked to now. */
   fsync(g->fd);
   done = now_us();

   if (g->prev)
   {
      int64_t gap = synced - g->prev;
      g->gap[gap < 12000 ? 0 : gap < 21000 ? 1 : gap < 29000 ? 2 : 3]++;
   }
   g->prev      = synced;
   g->wait_sum += synced - start;
   g->draw_sum += done - synced;
   if (synced - start > g->wait_max)
      g->wait_max = synced - start;
   if (done - synced > g->draw_max)
      g->draw_max = done - synced;
   /* also report as we go, in case the game is killed */
   if (++g->frames == 600)
      galla_report(g);
   return true;
}

/* RGUI hands over RGBA4444 to video drivers it has no special case for. */
static void galla_set_texture_frame(void *data, const void *frame, bool rgb32,
      unsigned width, unsigned height, float alpha)
{
   galla_t *g = (galla_t*)data;
   size_t i, n = (size_t)width * height;

   if (!frame || !n || !grow(&g->menu, &g->menu_cap, n))
      return;
   if (rgb32)
      memcpy(g->menu, frame, n * 4);
   else
      for (i = 0; i < n; i++)
      {
         uint32_t c = ((const uint16_t*)frame)[i];
         g->menu[i] = 0xff000000u | (c >> 12) * 17 << 16
            | (c >> 8 & 15) * 17 << 8 | (c >> 4 & 15) * 17;
      }
   g->mw = width;
   g->mh = height;
}

static void galla_set_texture_enable(void *data, bool enable, bool full_screen)
{
   ((galla_t*)data)->menu_on = enable;
}

static const video_poke_interface_t galla_poke = {
   .set_texture_frame  = galla_set_texture_frame,
   .set_texture_enable = galla_set_texture_enable,
};

static void galla_get_poke_interface(void *data,
      const video_poke_interface_t **iface) { *iface = &galla_poke; }
static void galla_set_nonblock_state(void *data, bool toggle,
      bool adaptive_vsync, unsigned swap_interval)
{
   ((galla_t*)data)->nonblock = toggle;
}
static bool galla_true(void *data) { return true; }
static bool galla_suppress(void *data, bool enable) { return false; }
static bool galla_windowed(void *data) { return false; }
static bool galla_set_shader(void *data, enum rarch_shader_type type,
      const char *path) { return false; }

static void galla_viewport_info(void *data, struct video_viewport *vp)
{
   galla_t *g = (galla_t*)data;
   memset(vp, 0, sizeof(*vp));
   vp->width  = vp->full_width  = (g->rot & 1) ? g->h : g->w;
   vp->height = vp->full_height = (g->rot & 1) ? g->w : g->h;
}

video_driver_t video_galla = {
   .init                 = galla_init,
   .frame                = galla_frame,
   .set_nonblock_state   = galla_set_nonblock_state,
   .alive                = galla_true,
   .focus                = galla_true,
   .suppress_screensaver = galla_suppress,
   .has_windowed         = galla_windowed,
   .set_shader           = galla_set_shader,
   .free                 = galla_free,
   .ident                = "galla",
   .viewport_info        = galla_viewport_info,
   .poke_interface       = galla_get_poke_interface,
};
