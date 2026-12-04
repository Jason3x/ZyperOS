/* SPDX-License-Identifier: GPL-3.0-only */
/* src/linknet.c's linknet_cut on this computer's kernel: a stand-in for a
 * Gambatte core blocked in its read on a link whose other end is gone (the
 * cable out, 2026-12-03: each core held there until the patch's ten
 * seconds), and the launcher's cut letting it go at once.
 *
 *   1  a TCP connection on the loopback, on a port as Gambatte's: the
 *      "core" thread blocked in recv() on one end, nothing coming, no
 *      timeout on the socket (the core has none any more)
 *   2  linknet_cut(port) destroys both ends (SOCK_DESTROY), and the read
 *      returns at once with ECONNABORTED, within 500 ms
 *   3  the listening socket is left: a new connection is taken on it, as
 *      the server's core takes the other one's when it comes back
 *   4  a port with nothing on it is 0 cut, and a cut of the other port
 *      leaves this one's connection alone
 *
 * Linux alone, as root or in a user and network namespace of its own (the
 * kernel asks CAP_NET_ADMIN for SOCK_DESTROY); without either, or on a
 * kernel without CONFIG_INET_DIAG_DESTROY, it says it skipped and why.
 *
 *     cc -o linkcut-check tools/linkcut-check.c src/linknet.c -lpthread
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "../src/linknet.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static long long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

#ifdef __linux__
/* The "core": blocked in its read until something lets it go */
static struct {
	int fd;
	volatile int done;
	ssize_t got;
	int err;
	long long at;
} g_core;

static void *core_read(void *arg)
{
	unsigned char b[2];

	(void)arg;
	g_core.got = recv(g_core.fd, b, sizeof b, 0);
	g_core.err = g_core.got < 0 ? errno : 0;
	g_core.at = now_ms();
	g_core.done = 1;
	return NULL;
}

/* A listening socket on 127.0.0.1, its port into *port */
static int listen_on(int *port)
{
	struct sockaddr_in a;
	socklen_t al = sizeof a;
	int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;

	if (s < 0) return -1;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || listen(s, 2) < 0 ||
	    getsockname(s, (struct sockaddr *)&a, &al) < 0) {
		close(s);
		return -1;
	}
	*port = ntohs(a.sin_port);
	return s;
}

static int connect_to(int port)
{
	struct sockaddr_in a;
	int s = socket(AF_INET, SOCK_STREAM, 0);

	if (s < 0) return -1;
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short)port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (connect(s, (struct sockaddr *)&a, sizeof a) < 0) {
		close(s);
		return -1;
	}
	return s;
}

/* Not root: a user namespace and a network namespace of this process's
 * own, where it has CAP_NET_ADMIN, and its loopback up. False when the
 * kernel will not make them (Ubuntu's AppArmor can refuse them). */
static bool own_namespace(void)
{
	char map[64];
	int fd, s;
	struct ifreq ifr;
	uid_t uid = getuid();
	gid_t gid = getgid();

	if (unshare(CLONE_NEWUSER | CLONE_NEWNET) < 0) return false;
	fd = open("/proc/self/setgroups", O_WRONLY);
	if (fd >= 0) { if (write(fd, "deny", 4) < 0) { } close(fd); }
	snprintf(map, sizeof map, "0 %u 1", (unsigned)uid);
	fd = open("/proc/self/uid_map", O_WRONLY);
	if (fd < 0 || write(fd, map, strlen(map)) < 0) { if (fd >= 0) close(fd); return false; }
	close(fd);
	snprintf(map, sizeof map, "0 %u 1", (unsigned)gid);
	fd = open("/proc/self/gid_map", O_WRONLY);
	if (fd < 0 || write(fd, map, strlen(map)) < 0) { if (fd >= 0) close(fd); return false; }
	close(fd);
	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0) return false;
	memset(&ifr, 0, sizeof ifr);
	snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "lo");
	ifr.ifr_flags = IFF_UP | IFF_LOOPBACK | IFF_RUNNING;
	if (ioctl(s, SIOCSIFFLAGS, &ifr) < 0) { close(s); return false; }
	close(s);
	return true;
}

int main(void)
{
	pthread_t th;
	int lis, port, peer, conn, other_lis, other_port, other_peer, other_conn, n;
	long long t0;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (geteuid() != 0 && !own_namespace()) {
		printf("linkcut: skipped, no CAP_NET_ADMIN here (not root, and no namespace of its own: %s)\n",
		       strerror(errno));
		return 0;
	}
	/* 4 first: nothing on a port, nothing cut */
	lis = listen_on(&port);
	if (lis < 0) { printf("FAIL no listening socket: %s\n", strerror(errno)); return 1; }
	n = linknet_cut(port);
	if (n < 0 && errno == EOPNOTSUPP) {
		printf("linkcut: skipped, this computer's kernel has no CONFIG_INET_DIAG_DESTROY\n");
		return 0;
	}
	CHECK(n == 0);

	/* 1: the connection, and the core blocked in its read on it */
	peer = connect_to(port);
	conn = accept(lis, NULL, NULL);
	CHECK(peer >= 0 && conn >= 0);
	other_lis = listen_on(&other_port);
	other_peer = connect_to(other_port);
	other_conn = accept(other_lis, NULL, NULL);
	CHECK(other_peer >= 0 && other_conn >= 0);
	g_core.fd = conn;
	pthread_create(&th, NULL, core_read, NULL);
	usleep(300 * 1000);
	CHECK(!g_core.done);

	/* 2: the cut lets it go at once */
	t0 = now_ms();
	n = linknet_cut(port);
	if (n < 0) printf("linknet_cut: %s\n", strerror(errno));
	CHECK(n == 2);
	while (!g_core.done && now_ms() - t0 < 3000) usleep(10 * 1000);
	CHECK(g_core.done);
	if (g_core.done) {
		CHECK(g_core.got < 0 && g_core.err == ECONNABORTED);
		CHECK(g_core.at - t0 <= 500);
		pthread_join(th, NULL);
		printf("linkcut: the read let go after %lld ms (%s)\n", g_core.at - t0,
		       g_core.got < 0 ? strerror(g_core.err) : "data");
	}

	/* 3: the listening socket is still there and takes the next one */
	close(peer);
	close(conn);
	peer = connect_to(port);
	conn = peer >= 0 ? accept(lis, NULL, NULL) : -1;
	CHECK(peer >= 0 && conn >= 0);

	/* 4: the other port's connection was not touched */
	{
		unsigned char b = 7, r = 0;

		CHECK(send(other_peer, &b, 1, 0) == 1 && recv(other_conn, &r, 1, 0) == 1 && r == 7);
	}
	if (fails) { printf("linkcut: %d failed\n", fails); return 1; }
	printf("linkcut: ok\n");
	return 0;
}
#else
int main(void)
{
	(void)now_ms;
	(void)fails;
	printf("linkcut: skipped, SOCK_DESTROY is Linux's\n");
	return 0;
}
#endif
