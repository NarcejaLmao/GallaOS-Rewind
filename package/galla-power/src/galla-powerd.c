#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define MAX_DEVICES 64
#define EVENT_PATH  "/dev/input/event%d"
#define SUSPEND_CMD "/usr/sbin/galla-suspend"
#define SETTINGS    "/userdata/power-settings"
#define SCREEN_STATE "/run/galla-screen-state"

struct input_dev { int fd; int has_power; char path[64]; };
static struct input_dev devices[MAX_DEVICES];
static int dim_seconds = 30, suspend_seconds = 300;

static int has_event(int fd, int type)
{
    unsigned long bits[(EV_MAX + 8 * sizeof(unsigned long)) / (8 * sizeof(unsigned long))];
    memset(bits, 0, sizeof(bits));
    if (ioctl(fd, EVIOCGBIT(0, sizeof(bits)), bits) < 0) return 0;
    return !!(bits[type / (8 * sizeof(unsigned long))] &
              (1UL << (type % (8 * sizeof(unsigned long)))));
}

static int supports_power(int fd)
{
    unsigned long bits[(KEY_MAX + 8 * sizeof(unsigned long)) / (8 * sizeof(unsigned long))];
    memset(bits, 0, sizeof(bits));
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0) return 0;
    return !!(bits[KEY_POWER / (8 * sizeof(unsigned long))] &
              (1UL << (KEY_POWER % (8 * sizeof(unsigned long)))));
}

static void enable_wakeup(const char *event)
{
    char path[160];
    snprintf(path, sizeof(path), "/sys/class/input/%s/device/power/wakeup", event);
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd >= 0) { (void)write(fd, "enabled\n", 8); close(fd); }
}

static void scan_devices(void)
{
    for (int n = 0; n < MAX_DEVICES; n++) {
        char path[64], name[128];
        snprintf(path, sizeof(path), EVENT_PATH, n);
        int known = 0;
        for (int i = 0; i < MAX_DEVICES; i++)
            if (devices[i].fd >= 0 && !strcmp(devices[i].path, path)) known = 1;
        if (known) continue;
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        int power = supports_power(fd);
        if (!power && !has_event(fd, EV_KEY) && !has_event(fd, EV_ABS) && !has_event(fd, EV_REL)) {
            close(fd); continue;
        }
        int slot = -1;
        for (int i = 0; i < MAX_DEVICES; i++) if (devices[i].fd < 0) { slot = i; break; }
        if (slot < 0) { close(fd); return; }
        memset(name, 0, sizeof(name));
        (void)ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
        devices[slot].fd = fd;
        devices[slot].has_power = power;
        snprintf(devices[slot].path, sizeof(devices[slot].path), "%s", path);
        if (power) {
            char *base = strrchr(path, '/');
            enable_wakeup(base ? base + 1 : path);
        }
        fprintf(stderr, "galla-powerd: monitoring %s (%s)%s\n", path, name,
                power ? " [power/wakeup]" : "");
    }
}

static void load_settings(void)
{
    static time_t next;
    time_t now = time(NULL);
    if (now < next) return;
    next = now + 1;
    FILE *f = fopen(SETTINGS, "r");
    if (!f) return;
    int dim = dim_seconds, suspend = suspend_seconds;
    if (fscanf(f, "%d %d", &dim, &suspend) >= 1) {
        if (dim >= 0 && dim <= 86400) dim_seconds = dim;
        if (suspend >= 0 && suspend <= 86400) suspend_seconds = suspend;
    }
    fclose(f);
}

static void set_screen_state(int state)
{
    int fd = open(SCREEN_STATE, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd >= 0) {
        char value[8];
        int n = snprintf(value, sizeof(value), "%d\n", state);
        (void)write(fd, value, (size_t)n);
        close(fd);
    }
}

static void wait_for_release(int fd)
{
    struct pollfd p = { .fd = fd, .events = POLLIN };
    for (;;) {
        struct input_event ev;
        int rc = poll(&p, 1, 100);
        if (rc <= 0) {
            unsigned long keys[(KEY_MAX + 8 * sizeof(unsigned long)) / (8 * sizeof(unsigned long))];
            memset(keys, 0, sizeof(keys));
            if (ioctl(fd, EVIOCGKEY(sizeof(keys)), keys) >= 0 &&
                !(keys[KEY_POWER / (8 * sizeof(unsigned long))] &
                  (1UL << (KEY_POWER % (8 * sizeof(unsigned long)))))) return;
            continue;
        }
        while (read(fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev))
            if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 0) return;
    }
}

static void suspend_now(int power_fd)
{
    fprintf(stderr, "galla-powerd: suspending system\n");
    (void)system(SUSPEND_CMD);
    set_screen_state(0);
    if (power_fd >= 0) wait_for_release(power_fd);
    fprintf(stderr, "galla-powerd: resumed\n");
}

int main(void)
{
    for (int i = 0; i < MAX_DEVICES; i++) devices[i].fd = -1;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    time_t last_activity = ts.tv_sec;
    int screen_state = 0;
    fprintf(stderr, "galla-powerd: started; managing system idle, dim and suspend\n");

    for (;;) {
        struct pollfd p[MAX_DEVICES];
        int map[MAX_DEVICES], count = 0;
        scan_devices();
        load_settings();
        for (int i = 0; i < MAX_DEVICES; i++) if (devices[i].fd >= 0) {
            p[count] = (struct pollfd){ .fd = devices[i].fd, .events = POLLIN };
            map[count++] = i;
        }
        int rc = count ? poll(p, (nfds_t)count, 250) : (usleep(250000), 0);
        if (rc > 0) for (int i = 0; i < count; i++) {
            struct input_event ev;
            if (!(p[i].revents & POLLIN)) continue;
            while (read(p[i].fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
                int index = map[i];
                if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1 && devices[index].has_power) {
                    int fd = p[i].fd;
                    suspend_now(fd);
                    clock_gettime(CLOCK_MONOTONIC, &ts);
                    last_activity = ts.tv_sec;
                    screen_state = 0;
                    continue;
                }
                if ((ev.type == EV_KEY && (ev.value == 1 || ev.value == 2)) ||
                    ev.type == EV_ABS || ev.type == EV_REL) {
                    clock_gettime(CLOCK_MONOTONIC, &ts);
                    last_activity = ts.tv_sec;
                    if (screen_state != 0) { set_screen_state(0); screen_state = 0; }
                }
            }
        }

        clock_gettime(CLOCK_MONOTONIC, &ts);
        int idle = (int)(ts.tv_sec - last_activity);
        int want = dim_seconds > 0 && idle >= dim_seconds ? 1 : 0;
        if (want != screen_state) { set_screen_state(want); screen_state = want; }
        if (suspend_seconds > 0 && idle >= suspend_seconds) {
            int wake_fd = -1;
            for (int i = 0; i < MAX_DEVICES; i++)
                if (devices[i].fd >= 0 && devices[i].has_power) { wake_fd = devices[i].fd; break; }
            suspend_now(wake_fd);
            clock_gettime(CLOCK_MONOTONIC, &ts);
            last_activity = ts.tv_sec;
            screen_state = 0;
        }
        for (int i = 0; i < MAX_DEVICES; i++) if (devices[i].fd >= 0) {
            char name[64];
            if (ioctl(devices[i].fd, EVIOCGNAME(sizeof(name)), name) < 0 && errno == ENODEV) {
                close(devices[i].fd); devices[i].fd = -1;
                devices[i].path[0] = 0; devices[i].has_power = 0;
            }
        }
    }
}
