/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_STICKHERO_H
#define ZYPEROS_STICKHERO_H

/* Try It's stand-in game (src/stickcal_screen.h, DESIGN.md 11.74), the part
 * of it that is plain C with no SDL, so tools/stickhero-check.c holds it to
 * its rules. */

#include <math.h>
#include <stdbool.h>

/* ---- the hills ------------------------------------------------------------
 *
 * The strip's hills stand a pair every SH_HILL_EVERY units of their own
 * ground, which goes by at SH_HILL_SLOW of the hero's. A pair's two greens
 * swap with the next pair's, so a pair's greens are its own number's, the
 * number it keeps for as long as it is on the strip. (They were the number
 * of its place across the strip, which a pair leaves each time the strip
 * has gone one gap along: every pair then swapped its greens at once, each
 * 1029 units walked.) */
#define SH_HILL_EVERY  360.0f
#define SH_HILL_SLOW 0.35f

/* The pair `i` places from the strip's left edge (-1: the one that may
 * still reach in from before it) with the hero `off` units along: where it
 * begins, from the strip's left edge, and whether its greens are the
 * swapped ones */
static inline float sh_hill_x(float off, int i, bool *swapped)
{
	const float along = off * SH_HILL_SLOW;
	const float first = floorf(along / SH_HILL_EVERY);
	const long  n = (long)first + i;

	*swapped = (n & 1) != 0;
	return (float)n * SH_HILL_EVERY - along;
}

#endif
