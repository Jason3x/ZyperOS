/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro's sticks for the stick calibration (src/stickcal.h).
 * No driver reads them: sppad does (tools/sppad.c), the program its system
 * starts before the launcher, and every program reads the gamepad it makes.
 * It takes a gain for each direction as the R36S's joypad driver does,
 * percent of a reading's distance from the centre, on its socket (SP_SOCK,
 * the commands in tools/sppad.h), and where it has none it learns the
 * direction's reach as it goes, as it did before the calibration. sppad
 * keeps nothing: the launcher gives the kept gains at each start.
 *
 * A device with this file in its build (src/device/build.h, `sticks`) has
 * these sticks, while sppad's socket is there. */
#include "stickcal.h"
#include "../../tools/sppad.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define ASK_MS 300   /* the longest sppad's answer is waited for */

/* sppad's socket: its own, or $ZYPEROS_SPPAD_SOCKET's for a check on a
 * computer, which talks to a stand-in there (as ZYPEROS_MP4_SOCKET does
 * mp4d's) */
static const char *sock_path(void)
{
	const char *v = getenv("ZYPEROS_SPPAD_SOCKET");

	return v && *v ? v : SP_SOCK;
}

/* One command to sppad and the gains it answers with, into g; true when it
 * answered with all eight. `measuring` (NULL: not wanted) says whether it
 * measures. */
static bool ask(const char *cmd, int g[STICKCAL_DIRS], bool *measuring)
{
	struct sockaddr_un me, it;
	char reply[SP_REPLY + 1];
	struct pollfd p;
	ssize_t got;
	const char *s;
	int fd, i;
	bool ok = false;

	for (i = 0; i < STICKCAL_DIRS; i++) g[i] = 0;
	if (measuring) *measuring = false;
	memset(&me, 0, sizeof me);
	memset(&it, 0, sizeof it);
	me.sun_family = it.sun_family = AF_UNIX;
	snprintf(it.sun_path, sizeof it.sun_path, "%s", sock_path());
	/* Its answer comes back to a socket of this process's own */
	snprintf(me.sun_path, sizeof me.sun_path, "%s.%d", sock_path(), (int)getpid());
	if ((fd = socket(AF_UNIX, SOCK_DGRAM, 0)) < 0) return false;
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	unlink(me.sun_path);
	if (bind(fd, (struct sockaddr *)&me, sizeof me) != 0 || connect(fd, (struct sockaddr *)&it, sizeof it) != 0 ||
	    send(fd, cmd, strlen(cmd), 0) < 0) {
		fprintf(stderr, "stickcal: sppad (%s), %s: %s\n", it.sun_path, cmd, strerror(errno));
		goto out;
	}
	p.fd = fd;
	p.events = POLLIN;
	if (poll(&p, 1, ASK_MS) <= 0 || (got = recv(fd, reply, sizeof reply - 1, 0)) <= 0) {
		fprintf(stderr, "stickcal: sppad (%s) did not answer %s\n", it.sun_path, cmd);
		goto out;
	}
	reply[got] = '\0';
	if (strncmp(reply, "gains ", 6)) {
		fprintf(stderr, "stickcal: sppad answered %s with \"%s\"\n", cmd, reply);
		goto out;
	}
	s = reply + 6;
	for (i = 0; i < STICKCAL_DIRS; i++) {
		char *end;

		g[i] = (int)strtol(s, &end, 10);
		if (end == s) break;
		s = end;
	}
	ok = i == STICKCAL_DIRS;
	if (measuring) *measuring = ok && !strcmp(s, " measure");
out:
	close(fd);
	unlink(me.sun_path);
	return ok;
}

static bool here(void)
{
	return access(sock_path(), W_OK) == 0;
}

static int measure(void)
{
	int g[STICKCAL_DIRS];
	bool on;

	return ask("measure", g, &on) && on ? STICKCAL_DIRS : 0;
}

static bool read_gains(int g[STICKCAL_DIRS])
{
	int i;

	if (!ask("state", g, NULL)) return false;
	for (i = 0; i < STICKCAL_DIRS; i++)
		if (!g[i]) return false;
	return true;
}

/* g given; how many directions took theirs: a gain as given, a learned one
 * learning (below 0, or 0 before its stick has rested) */
static int write_gains(const int g[STICKCAL_DIRS])
{
	char cmd[128];
	int now[STICKCAL_DIRS], i, n = 0;
	size_t k;

	k = (size_t)snprintf(cmd, sizeof cmd, "gains");
	for (i = 0; i < STICKCAL_DIRS; i++) k += (size_t)snprintf(cmd + k, sizeof cmd - k, " %d", g[i]);
	if (!ask(cmd, now, NULL)) return 0;
	for (i = 0; i < STICKCAL_DIRS; i++)
		if ((g[i] >= 1 && g[i] <= STICKCAL_GAIN_MAX) ? now[i] == g[i] : g[i] < 0 && now[i] <= 0) n++;
	return n;
}

/* sppad's own: every direction learned as it goes, as before any
 * calibration */
static int own(void)
{
	static const int learn[STICKCAL_DIRS] = { -1, -1, -1, -1, -1, -1, -1, -1 };
	const int n = write_gains(learn);

	fprintf(stderr, "stickcal: reset, sppad learns each direction's reach as it goes (%d of %d)\n", n,
	        STICKCAL_DIRS);
	return n;
}

static const stickcal_gains reader = {
	.here = here, .measure = measure, .read = read_gains, .write = write_gains, .own = own,
};

const stickcal_gains *plat_stick_gains(void)
{
	return &reader;
}
