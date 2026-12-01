/* SPDX-License-Identifier: GPL-3.0-only */
/* The sticks' calibration (src/stickcal.h), against a folder standing for
 * the joypad driver's (plastron's 8-px2-joypad-stick-tuning):
 *
 *   - the gain: a reach measured at gain 100 meets full scale at 98% of
 *     it, so Tarik's R36S-V21's X to the left, 652 at gain 100 (1304 at
 *     the board's 200), gets 282; a full reach of 1800 gets 102; a reach
 *     whose gain the driver does not take (outside 1..1000) gets none;
 *   - at the start: only the directions the database keeps are written,
 *     each its gain and a line end, into its own file; a kept value with
 *     no gain is left out; nothing kept, nothing written (the device
 *     tree's gains, as before);
 *   - for the measure: every direction at 100.
 *
 *   make check-stickcal
 */
#include "../src/stickcal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;

#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)

static char dir[64];

/* The file of direction i: its text, "" when absent */
static const char *file(int i)
{
	static char text[32];
	char path[128];
	FILE *f;
	size_t n;

	snprintf(path, sizeof path, "%s/%s_tuning", dir, stickcal_name(i));
	text[0] = '\0';
	if (!(f = fopen(path, "r"))) return text;
	n = fread(text, 1, sizeof text - 1, f);
	text[n] = '\0';
	fclose(f);
	return text;
}

/* The eight files, empty, as the driver has them (the launcher opens them
 * to write, never makes them) */
static void files_fresh(void)
{
	int i;

	for (i = 0; i < STICKCAL_DIRS; i++) {
		char path[128];
		FILE *f;

		snprintf(path, sizeof path, "%s/%s_tuning", dir, stickcal_name(i));
		if ((f = fopen(path, "w"))) fclose(f);
	}
}

int main(void)
{
	char dbpath[96];
	db *d;
	int i, n;

	/* The gain */
	CHECK(stickcal_gain(652) == 282, "652 at 100: %d, not 282", stickcal_gain(652));
	CHECK(stickcal_gain(1800) == 102, "1800 at 100: %d, not 102", stickcal_gain(1800));
	CHECK(stickcal_gain(900) == 204, "900 at 100: %d, not 204", stickcal_gain(900));
	CHECK(stickcal_gain(0) == 0 && stickcal_gain(-5) == 0, "no reach given a gain");
	CHECK(stickcal_gain(150) == 0, "a reach of 150 needs 1224%%, past the driver's 1000: %d", stickcal_gain(150));
	CHECK(stickcal_gain(184) == 998, "184 at 100: %d, not 998", stickcal_gain(184));
	for (i = 0; i < STICKCAL_DIRS; i++)
		CHECK(!strncmp(stickcal_key(i), "stick.", 6) && !strncmp(stickcal_name(i), "abs_", 4),
		      "direction %d: %s, %s", i, stickcal_key(i), stickcal_name(i));
	CHECK(!strcmp(stickcal_name(0), "abs_x_neg") && !strcmp(stickcal_key(7), "stick.ry.pos"),
	      "the directions' order");

	snprintf(dir, sizeof dir, "/tmp/stickcal-check-XXXXXX");
	if (!mkdtemp(dir)) return 2;
	snprintf(dbpath, sizeof dbpath, "%s/zyperos.db", dir);
	if (!(d = db_open(dbpath, DB_DEVICE))) { fprintf(stderr, "FAIL no database\n"); return 1; }

	/* Nothing kept: nothing written */
	files_fresh();
	n = stickcal_apply(d, dir);
	CHECK(n == 0, "nothing kept, %d written", n);
	for (i = 0; i < STICKCAL_DIRS; i++) CHECK(!*file(i), "nothing kept, %s says \"%s\"", stickcal_name(i), file(i));

	/* Two kept, one with no gain: the one written alone */
	db_set_int(d, "stick.x.neg", 652);
	db_set_int(d, "stick.rx.pos", 20);
	n = stickcal_apply(d, dir);
	CHECK(n == 1, "one of two kept written: %d", n);
	CHECK(!strcmp(file(0), "282\n"), "abs_x_neg: \"%s\", not 282", file(0));
	CHECK(!*file(5), "a reach of 20 written: \"%s\"", file(5));
	for (i = 1; i < STICKCAL_DIRS; i++) if (i != 5) CHECK(!*file(i), "%s written: \"%s\"", stickcal_name(i), file(i));

	/* All eight: Tarik's R36S, at gain 100 (half its log's values at 200;
	 * the full sides clamped there, 900 standing in) */
	{
		static const int reach[STICKCAL_DIRS] = { 652, 900, 831, 707, 900, 615, 817, 788 };

		files_fresh();
		for (i = 0; i < STICKCAL_DIRS; i++) db_set_int(d, stickcal_key(i), reach[i]);
		n = stickcal_apply(d, dir);
		CHECK(n == STICKCAL_DIRS, "eight kept, %d written", n);
		for (i = 0; i < STICKCAL_DIRS; i++) {
			char want[16];

			snprintf(want, sizeof want, "%d\n", stickcal_gain(reach[i]));
			CHECK(!strcmp(file(i), want), "%s: \"%s\", not %s", stickcal_name(i), file(i), want);
		}
	}

	/* A driver without the files (an older kernel): none written, said */
	{
		char none[96];

		snprintf(none, sizeof none, "%s/none", dir);
		CHECK(stickcal_apply(d, none) == 0, "files that are not there written");
		CHECK(stickcal_measure(none) == 0, "measure into files that are not there");
	}

	/* The measure: all eight at 100 */
	files_fresh();
	n = stickcal_measure(dir);
	CHECK(n == STICKCAL_DIRS, "the measure wrote %d", n);
	for (i = 0; i < STICKCAL_DIRS; i++) CHECK(!strcmp(file(i), "100\n"), "measure: %s \"%s\"", stickcal_name(i), file(i));

	db_close(d);
	{
		char cmd[96];

		snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
		if (system(cmd) != 0) fprintf(stderr, "stickcal-check: %s left\n", dir);
	}
	if (fails) {
		fprintf(stderr, "check-stickcal: %d failed\n", fails);
		return 1;
	}
	printf("check-stickcal: each stick direction's gain from its calibration, written only where kept, "
	       "100 for the measure\n");
	return 0;
}
