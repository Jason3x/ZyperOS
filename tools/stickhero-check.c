/* SPDX-License-Identifier: GPL-3.0-only */
/* Try It's stand-in game (src/stickhero.h), the stick calibration's
 * (DESIGN.md 11.74):
 *
 *   - the hills: a pair keeps its two greens for as long as it is on the
 *     strip, walked either way, and the pairs stand a gap apart from before
 *     the strip's left edge on. The rule before (a pair's greens from its
 *     place across the strip) is run beside it and must be caught: every
 *     pair swapped each time the strip had gone one gap along.
 *
 *   make check-stickhero
 */
#include "../src/stickhero.h"

#include <stdio.h>

static int fails;

#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)

/* ---- the hills ----------------------------------------------------------- */

/* The rule before: where a pair is, and its greens by its place */
static float hill_before(float off, int i, bool *swapped)
{
	const float hill = fmodf(fmodf(off * 0.35f, 360.0f) + 360.0f, 360.0f);

	*swapped = i % 2 != 0;
	return (float)i * 360.0f - hill;
}

/* A pair's own number, from where it stands and how far the hero is */
static long pair_of(float x, float off)
{
	return lroundf((x + off * SH_HILL_SLOW) / SH_HILL_EVERY);
}

#define SEEN 64

/* The hero walked from `from` to `to` in steps of `by`: how many times a
 * pair on the strip changed its greens from one frame to the next */
static int swaps(float (*hill)(float, int, bool *), float from, float to, float by)
{
	const long base = pair_of(0, from < to ? from : to) - 4;
	int was[SEEN], now[SEEN], n = 0, k, i;
	float off;

	for (k = 0; k < SEEN; k++) was[k] = -1;
	for (off = from; by > 0 ? off <= to : off >= to; off += by) {
		for (k = 0; k < SEEN; k++) now[k] = -1;
		for (i = -1; i < 4; i++) {
			bool sw;
			const float x = hill(off, i, &sw);
			const long p = pair_of(x, off) - base;

			if (p < 0 || p >= SEEN) continue;
			now[p] = sw;
			if (was[p] >= 0 && was[p] != (int)sw) n++;
		}
		for (k = 0; k < SEEN; k++) was[k] = now[k];
	}
	return n;
}

static void hills(void)
{
	float off;

	/* 4000 units each way is 1400 of the hills' own: three gaps and more */
	CHECK(swaps(sh_hill_x, 0, 4000, 3.7f) == 0, "a pair changed its greens, walking right");
	CHECK(swaps(sh_hill_x, 0, -4000, -3.7f) == 0, "a pair changed its greens, walking left");
	CHECK(swaps(sh_hill_x, -900, 900, 10.0f) == 0, "a pair changed its greens across the start");
	CHECK(swaps(hill_before, 0, 4000, 3.7f) > 0, "the rule before is not caught: this check proves nothing");
	/* A gap apart, the first one before the left edge, and next pairs swapped */
	for (off = -3000; off <= 3000; off += 61.3f) {
		bool a, b;
		const float x0 = sh_hill_x(off, -1, &a), x1 = sh_hill_x(off, 0, &b);

		CHECK(fabsf(x1 - x0 - SH_HILL_EVERY) < 0.01f, "pairs %.1f apart at %.1f", x1 - x0, off);
		CHECK(x1 <= 0.01f && x1 > -SH_HILL_EVERY - 0.01f, "the first pair on the strip at %.1f (hero at %.1f)", x1, off);
		CHECK(a != b, "two pairs side by side with the same greens at %.1f", off);
	}
}

int main(void)
{
	hills();
	if (fails) {
		fprintf(stderr, "check-stickhero: %d failed\n", fails);
		return 1;
	}
	printf("check-stickhero: Try It's hills keep their greens as they go by\n");
	return 0;
}
