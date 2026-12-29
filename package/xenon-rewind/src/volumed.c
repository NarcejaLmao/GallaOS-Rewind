/* volumed: the volume buttons, and Menu + d-pad up/down, on every screen and in
 * games. Runs on its own, as AURKNIX's input_sense does.
 * usage: volumed [device...]   With no devices it watches /dev/input/event*. */
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define MAXIN 32

static const char *cmd = "/bin/sh /usr/bin/volume";
static int menu;

static void press(int code, int value)
{
	char line[512];
	const char *dir = NULL;
	if (code == BTN_MODE) menu = value != 0;
	if (!value) return;
	/* every new press goes to launcher.log, to show what the buttons send */
	if (value == 1) fprintf(stderr, "volumed: key %d\n", code);
	if (code == KEY_VOLUMEUP   || (menu && code == BTN_DPAD_UP))   dir = "up";
	if (code == KEY_VOLUMEDOWN || (menu && code == BTN_DPAD_DOWN)) dir = "down";
	if (!dir) return;
	snprintf(line, sizeof(line), "%s %s", cmd, dir);
	if (system(line)) fprintf(stderr, "volumed: could not run '%s'\n", line);
}

static int open_input(const char *path)
{
	char name[64] = "?";
	int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return -1;
	ioctl(fd, EVIOCGNAME(sizeof(name)), name);
	fprintf(stderr, "volumed: watching %s (%s)\n", path, name);
	return fd;
}

int main(int argc, char **argv)
{
	struct pollfd p[MAXIN];
	if (getenv("VOLUME_CMD")) cmd = getenv("VOLUME_CMD");
	for (int i = 0; i < MAXIN; i++) p[i] = (struct pollfd){ .fd = -1, .events = POLLIN };
	for (int i = 1; i < argc && i <= MAXIN; i++) p[i - 1].fd = open_input(argv[i]);

	for (;;) {
		int open_count = 0;
		for (int i = 0; i < MAXIN; i++) {
			if (argc == 1 && p[i].fd < 0) {      /* also picks up late devices */
				char path[32];
				snprintf(path, sizeof(path), "/dev/input/event%d", i);
				p[i].fd = open_input(path);
			}
			open_count += p[i].fd >= 0;
		}
		if (argc > 1 && !open_count) return 0;
		if (poll(p, MAXIN, 2000) <= 0) continue;
		for (int i = 0; i < MAXIN; i++) {
			struct input_event ev;
			ssize_t n;
			if (p[i].fd < 0 || !p[i].revents) continue;
			while ((n = read(p[i].fd, &ev, sizeof(ev))) == (ssize_t)sizeof(ev))
				if (ev.type == EV_KEY) press(ev.code, ev.value);
			if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
				close(p[i].fd);
				p[i].fd = -1;
			}
		}
	}
}
