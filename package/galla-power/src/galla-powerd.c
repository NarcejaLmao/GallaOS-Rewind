#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_DEVICES 64
#define EVENT_PATH  "/dev/input/event%d"
#define SUSPEND_CMD "/usr/sbin/galla-suspend"

struct input_dev { int fd; char path[64]; };
static struct input_dev devices[MAX_DEVICES];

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
        if (!supports_power(fd)) { close(fd); continue; }
        int slot = -1;
        for (int i = 0; i < MAX_DEVICES; i++) if (devices[i].fd < 0) { slot = i; break; }
        if (slot < 0) { close(fd); return; }
        memset(name, 0, sizeof(name));
        (void)ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
        devices[slot].fd = fd;
        snprintf(devices[slot].path, sizeof(devices[slot].path), "%s", path);
        char *base = strrchr(path, '/');
        enable_wakeup(base ? base + 1 : path);
        fprintf(stderr, "galla-powerd: monitoring %s (%s) for power/wakeup\n", path, name);
    }
}

/* Wait until the wake key has been released, so one long press cannot
 * immediately put the machine back to sleep after resume. */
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

int main(void)
{
    for (int i = 0; i < MAX_DEVICES; i++) devices[i].fd = -1;
    fprintf(stderr, "galla-powerd: started; Xenon UI is not required\n");
    for (;;) {
        struct pollfd p[MAX_DEVICES];
        int count = 0;
        scan_devices();
        for (int i = 0; i < MAX_DEVICES; i++) if (devices[i].fd >= 0) {
            p[count] = (struct pollfd){ .fd = devices[i].fd, .events = POLLIN };
            count++;
        }
        if (!count) { usleep(500000); continue; }
        int rc = poll(p, count, 1000);
        if (rc <= 0) continue;
        for (int i = 0; i < count; i++) {
            struct input_event ev;
            if (!(p[i].revents & POLLIN)) continue;
            while (read(p[i].fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
                if (ev.type != EV_KEY || ev.code != KEY_POWER || ev.value != 1) continue;
                int fd = p[i].fd;
                fprintf(stderr, "galla-powerd: power button pressed; suspending\n");
                (void)system(SUSPEND_CMD);
                /* A power-button wake should always bring the panel back on. */
                int state_fd = open("/run/galla-screen-state", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
                if (state_fd >= 0) { (void)write(state_fd, "0\n", 2); close(state_fd); }
                wait_for_release(fd);
                fprintf(stderr, "galla-powerd: resumed\n");
                break;
            }
        }
        for (int i = 0; i < MAX_DEVICES; i++) if (devices[i].fd >= 0) {
            /* Re-open nodes removed by hotplug. */
            char name[64];
            if (ioctl(devices[i].fd, EVIOCGNAME(sizeof(name)), name) < 0 && errno == ENODEV) {
                close(devices[i].fd); devices[i].fd = -1; devices[i].path[0] = 0;
            }
        }
    }
}
