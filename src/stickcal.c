/* SPDX-License-Identifier: GPL-3.0-only */
/* Each stick direction's calibration: src/stickcal.h */
#include "stickcal.h"

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *const names[STICKCAL_DIRS] = {
	"abs_x_neg", "abs_x_pos", "abs_y_neg", "abs_y_pos",
	"abs_rx_neg", "abs_rx_pos", "abs_ry_neg", "abs_ry_pos",
};
static const char *const keys[STICKCAL_DIRS] = {
	"stick.x.neg", "stick.x.pos", "stick.y.neg", "stick.y.pos",
	"stick.rx.neg", "stick.rx.pos", "stick.ry.neg", "stick.ry.pos",
};

const char *stickcal_name(int i) { return i >= 0 && i < STICKCAL_DIRS ? names[i] : ""; }
const char *stickcal_key(int i)  { return i >= 0 && i < STICKCAL_DIRS ? keys[i] : ""; }

int stickcal_gain(int reach)
{
	long g;

	if (reach <= 0) return 0;
	/* reach * KEEP% * gain / 100 = FULL, rounded */
	g = (100L * STICKCAL_FULL * 100 + (long)reach * STICKCAL_KEEP / 2) / ((long)reach * STICKCAL_KEEP);
	return g >= 1 && g <= 1000 ? (int)g : 0;
}

const char *stickcal_dir(void)
{
	static char dir[256];
	static bool looked;
	glob_t g;

	if (looked) return dir;
	looked = true;
	if (glob("/sys/bus/platform/drivers/rocknix-singleadc-joypad/*/abs_x_neg_tuning", 0, NULL, &g) == 0) {
		char *slash;

		snprintf(dir, sizeof dir, "%s", g.gl_pathv[0]);
		if ((slash = strrchr(dir, '/'))) *slash = '\0';
		globfree(&g);
	}
	return dir;
}

/* One direction's file: true when the driver took it */
static bool put(const char *dir, int i, int gain)
{
	char path[320], text[16];
	int fd, n;
	bool ok;

	snprintf(path, sizeof path, "%s/%s_tuning", dir, names[i]);
	n = snprintf(text, sizeof text, "%d\n", gain);
	if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) {
		fprintf(stderr, "stickcal: %s: %s\n", path, strerror(errno));
		return false;
	}
	ok = write(fd, text, (size_t)n) == n;
	if (!ok) fprintf(stderr, "stickcal: %s %d: %s\n", path, gain, strerror(errno));
	close(fd);
	return ok;
}

int stickcal_apply(db *d, const char *dir)
{
	char said[400] = "";
	int i, n = 0;

	if (!dir) dir = stickcal_dir();
	if (!d || !*dir) return 0;
	for (i = 0; i < STICKCAL_DIRS; i++) {
		int reach, gain;

		if (!db_has(d, keys[i])) continue;
		reach = db_get_int(d, keys[i], 0);
		if (!(gain = stickcal_gain(reach))) {
			fprintf(stderr, "stickcal: %s kept as %d, which no gain the driver takes meets; left as it is\n",
			        keys[i], reach);
			continue;
		}
		if (put(dir, i, gain)) {
			size_t k = strlen(said);

			snprintf(said + k, sizeof said - k, "%s%s %d -> %d%%", n ? ", " : "", names[i] + 4, reach, gain);
			n++;
		}
	}
	if (n) fprintf(stderr, "stickcal: the sticks' gains from their calibration: %s\n", said);
	return n;
}

int stickcal_measure(const char *dir)
{
	int i, n = 0;

	if (!dir) dir = stickcal_dir();
	if (!*dir) return 0;
	for (i = 0; i < STICKCAL_DIRS; i++) n += put(dir, i, 100);
	return n;
}
