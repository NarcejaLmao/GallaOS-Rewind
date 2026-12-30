#define _GNU_SOURCE
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define LED_CONFIG "/userdata/leds"
#define SCREEN_STATE "/run/galla-screen-state"
#define LED_ROOT "/sys/class/leds"
#define BACKLIGHT_ROOT "/sys/class/backlight"

enum { RAINBOW, SOLID, BLINK, BREATHE };
static int led_on, led_mode, led_color, led_bright = 100;
static const unsigned colors[] = {0xff0000,0x00ff00,0x0000ff,0xffff00,0x00ffff,0xff00ff,0xffffff};
static char mode_sent[24] = "";
static int dim_sent = -2, screen_sent = -1, saved_brightness = -1;

static void read_config(void)
{
    static struct timespec last;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    if (now.tv_sec == last.tv_sec && now.tv_nsec - last.tv_nsec < 200000000) return;
    last = now;
    FILE *f = fopen(LED_CONFIG, "r");
    if (!f) { led_on = 0; return; }
    int on = 0, mode = 0, color = 0, bright = 100;
    if (fscanf(f, "%d %d %d %d", &on, &mode, &color, &bright) >= 1) {
        led_on = !!on;
        led_mode = mode >= 0 && mode <= BREATHE ? mode : RAINBOW;
        led_color = color >= 0 && color < 7 ? color : 0;
        led_bright = bright >= 10 && bright <= 100 && bright % 10 == 0 ? bright : 100;
    }
    fclose(f);
}

static int write_value(const char *path, const char *value)
{
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    int ok = fputs(value, f) >= 0;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static int screen_state(void)
{
    FILE *f = fopen(SCREEN_STATE, "r");
    int state = 0;
    if (f) { (void)fscanf(f, "%d", &state); fclose(f); }
    return state < 0 || state > 2 ? 0 : state;
}

static void update_backlight(int state)
{
    if (state == screen_sent) return;
    DIR *d = opendir(BACKLIGHT_ROOT);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        char path[512], value[32];
        if (e->d_name[0] == '.') continue;
        snprintf(path, sizeof(path), "%s/%s/brightness", BACKLIGHT_ROOT, e->d_name);
        FILE *f = fopen(path, "r");
        if (f) { if (fgets(value, sizeof(value), f) && saved_brightness < 1) saved_brightness = atoi(value); fclose(f); }
        if (saved_brightness < 1) saved_brightness = 100;
        int level = state == 0 ? saved_brightness : state == 1 ? saved_brightness / 4 + 1 : 0;
        snprintf(value, sizeof(value), "%d", level);
        write_value(path, value);
        snprintf(path, sizeof(path), "%s/%s/bl_power", BACKLIGHT_ROOT, e->d_name);
        write_value(path, state == 2 ? "4" : "0");
    }
    if (d) closedir(d);
    screen_sent = state;
}

static void update_leds(int state, unsigned long ms)
{
    int dim = led_mode == RAINBOW && led_bright < 100 ? (42 * led_bright * led_bright + 5000) / 10000 : -1;
    if (dim == 0) dim = 1;
    if (dim != dim_sent) {
        DIR *d = opendir(LED_ROOT);
        struct dirent *e;
        int applied = 0;
        while (d && (e = readdir(d))) if (!strncmp(e->d_name, "awinic", 6)) {
            char path[512], value[16];
            snprintf(path, sizeof(path), "%s/%s/dim", LED_ROOT, e->d_name);
            if (dim < 0) applied |= write_value(path, "auto");
            else { snprintf(value, sizeof(value), "%d", dim); applied |= write_value(path, value); }
        }
        if (d) closedir(d);
        /* Keep retrying until sysfs is present and accepts the setting. */
        if (applied) dim_sent = dim;
    }
    int level = 255;
    if (led_mode == BLINK) level = (ms / 1000) & 1 ? 0 : 255;
    if (led_mode == BREATHE) { int step = (ms / 100) % 40; level = (step < 20 ? step : 40 - step) * 255 / 20; }
    level = level * led_bright / 100;
    char mode[24];
    if (!led_on || state == 2) strcpy(mode, "off");
    else if (led_mode == RAINBOW) strcpy(mode, "flow");
    else {
        unsigned c = colors[led_color];
        snprintf(mode, sizeof(mode), "%02x%02x%02x", (c >> 16 & 255) * level / 255,
                 (c >> 8 & 255) * level / 255, (c & 255) * level / 255);
    }
    if (strcmp(mode, mode_sent)) {
        char path[512];
        snprintf(path, sizeof(path), "%s/awinic1/device/rgb_mode", LED_ROOT);
        /* Do not cache a failed write: the LED driver may appear after this
         * daemon starts, and failed writes must be retried on later passes. */
        if (write_value(path, mode))
            snprintf(mode_sent, sizeof(mode_sent), "%s", mode);
    }
}

int main(void)
{
    fprintf(stderr, "galla-displayd: managing backlight and joystick LEDs\n");
    for (;;) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        unsigned long ms = (unsigned long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
        read_config();
        int state = screen_state();
        update_backlight(state);
        update_leds(state, ms);
        usleep(100000);
    }
}
