/* GallaOS system power-button daemon.
 * Owns KEY_POWER independently of Xenon UI and uses Linux suspend-to-RAM.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define MAX_DEVICES 64
#define PATH_LEN 256

struct power_input { int fd; char event[PATH_LEN]; char wake[PATH_LEN]; };
static struct power_input inputs[MAX_DEVICES];
static int ninputs;

static int write_text(const char *path, const char *value)
{
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    size_t len = strlen(value);
    ssize_t n = write(fd, value, len);
    int saved = errno;
    close(fd);
    errno = saved;
    return n == (ssize_t)len ? 0 : -1;
}

static int read_text(const char *path, char *buf, size_t size)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t n = read(fd, buf, size - 1);
    int saved = errno;
    close(fd);
    errno = saved;
    if (n <= 0) return -1;
    buf[n] = '\0';
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
    return 0;
}

static int has_power_key(int fd)
{
    unsigned long bits[(KEY_MAX / (8 * sizeof(unsigned long))) + 1];
    memset(bits, 0, sizeof(bits));
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0) return 0;
    return !!(bits[KEY_POWER / (8 * sizeof(unsigned long))] &
              (1UL << (KEY_POWER % (8 * sizeof(unsigned long)))));
}

static int enable_wakeup(const char *event, char *chosen, size_t chosen_size)
{
    char path[PATH_LEN], value[32];
    const char *suffix[] = { "/device/power/wakeup", "/device/device/power/wakeup" };
    for (size_t i = 0; i < sizeof(suffix) / sizeof(suffix[0]); i++) {
        snprintf(path, sizeof(path), "/sys/class/input/%s%s", event, suffix[i]);
        if (access(path, F_OK) != 0) continue;
        value[0] = '\0';
        if (read_text(path, value, sizeof(value))) continue;
        if (strcmp(value, "enabled") && write_text(path, "enabled")) continue;
        snprintf(chosen, chosen_size, "%s", path);
        return 0;
    }
    return -1;
}

static void discover_inputs(void)
{
    for (int i = 0; i < MAX_DEVICES; i++) {
        char path[PATH_LEN], wake[PATH_LEN] = "";
        int already = 0;
        snprintf(path, sizeof(path), "/dev/input/event%d", i);
        for (int j = 0; j < ninputs; j++)
            if (!strcmp(inputs[j].event, path)) already = 1;
        if (already || ninputs >= MAX_DEVICES) continue;
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (!has_power_key(fd)) { close(fd); continue; }
        if (enable_wakeup(strrchr(path, '/') + 1, wake, sizeof(wake))) {
            fprintf(stderr, "galla-powerd: cannot enable wakeup for %s\n", path);
            close(fd);
            continue;
        }
        /* Do not EVIOCGRAB: some handhelds expose power, volume and game
         * controls on one gpio-keys device. Xenon ignores KEY_POWER itself. */
        inputs[ninputs].fd = fd;
        snprintf(inputs[ninputs].event, sizeof(inputs[ninputs].event), "%s", path);
        snprintf(inputs[ninputs].wake, sizeof(inputs[ninputs].wake), "%s", wake);
        ninputs++;
        fprintf(stderr, "galla-powerd: power key owned by %s (wake enabled)\n", path);
    }
}

static int save_backlight(char *path, size_t path_size, char *brightness, size_t bright_size,
                          char *bl_power, size_t power_size)
{
    DIR *d = opendir("/sys/class/backlight");
    struct dirent *e;
    if (!d) return -1;
    int found = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        snprintf(path, path_size, "/sys/class/backlight/%.200s", e->d_name);
        char p[PATH_LEN + 32];
        snprintf(p, sizeof(p), "%s/brightness", path);
        if (read_text(p, brightness, bright_size)) continue;
        snprintf(p, sizeof(p), "%s/bl_power", path);
        if (read_text(p, bl_power, power_size)) bl_power[0] = '\0';
        found = 1;
        break;
    }
    closedir(d);
    return found ? 0 : -1;
}

static int suspend_system(void)
{
    char backlight[PATH_LEN] = "", brightness[32] = "", bl_power[32] = "";
    char led_mode[64] = "", state[64] = "";
    const char *led_path = "/sys/class/leds/awinic1/device/rgb_mode";
    int have_backlight = !save_backlight(backlight, sizeof(backlight), brightness,
                                         sizeof(brightness), bl_power, sizeof(bl_power));
    int have_led = !read_text(led_path, led_mode, sizeof(led_mode));

    if (read_text("/sys/power/state", state, sizeof(state)) || !strstr(state, "mem")) {
        fprintf(stderr, "galla-powerd: kernel does not support suspend-to-RAM\n");
        return -1;
    }

    if (have_led) write_text(led_path, "off");
    if (have_backlight) {
        char p[PATH_LEN + 32];
        snprintf(p, sizeof(p), "%s/brightness", backlight);
        write_text(p, "0");
        snprintf(p, sizeof(p), "%s/bl_power", backlight);
        write_text(p, "4");
    }
    sync();
    fprintf(stderr, "galla-powerd: entering suspend-to-RAM\n");
    if (write_text("/sys/power/state", "mem")) {
        fprintf(stderr, "galla-powerd: suspend failed: %s\n", strerror(errno));
        goto restore;
    }
    fprintf(stderr, "galla-powerd: resumed\n");

restore:
    if (have_backlight) {
        char p[PATH_LEN + 32];
        snprintf(p, sizeof(p), "%s/bl_power", backlight);
        if (bl_power[0]) write_text(p, bl_power);
        snprintf(p, sizeof(p), "%s/brightness", backlight);
        write_text(p, brightness);
    }
    if (have_led) write_text(led_path, led_mode);
    return 0;
}

static void wait_for_release(struct power_input *in)
{
    struct input_event ev;
    struct pollfd pfd = { .fd = in->fd, .events = POLLIN };
    for (;;) {
        int r = poll(&pfd, 1, 1500);
        if (r <= 0) return;
        while (read(in->fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev))
            if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 0) return;
    }
}

int main(void)
{
    signal(SIGTERM, SIG_IGN);
    signal(SIGINT, SIG_IGN);
    fprintf(stderr, "galla-powerd: starting system power manager\n");
    for (;;) {
        discover_inputs();
        if (!ninputs) {
            sleep(2);
            continue;
        }
        struct pollfd pfds[MAX_DEVICES];
        for (int i = 0; i < ninputs; i++) {
            pfds[i].fd = inputs[i].fd;
            pfds[i].events = POLLIN;
            pfds[i].revents = 0;
        }
        int r = poll(pfds, ninputs, 2000);
        if (r <= 0) continue;
        for (int i = 0; i < ninputs; i++) {
            if (!(pfds[i].revents & POLLIN)) continue;
            struct input_event ev;
            while (read(inputs[i].fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
                if (ev.type != EV_KEY || ev.code != KEY_POWER || ev.value != 1) continue;
                wait_for_release(&inputs[i]);
                suspend_system();
                /* Discard the wake press and any stale repeats before polling again. */
                while (read(inputs[i].fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) ;
                break;
            }
        }
    }
    return 0;
}
