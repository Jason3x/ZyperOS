/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-r36s-levels: the R36S's volume and brightness steps
 * (src/device/r36s_levels.h) and the boost past their top.
 *
 * The speaker's window: its top the old window's position 10, which a tester
 * on a V21 board called the loudest safe; the Pixel 2's speaker span under it
 * (read from src/device/pixel2_levels.h), so each press is the same number of
 * dB; every press a step up and none bigger than another by more than one raw
 * step. The jack's: the Pixel 2's EarPods floor, its top the stock kernel's
 * ceiling. No window past that ceiling, and the volume boost's limiter under
 * full scale, so with every cell open the speaker's peak is no more than the
 * top gives a loud game. The backlight's twelve rungs: equal ratios from the
 * stock firmware's lowest, 2, to 255, the gamma table dimming none of them,
 * and the brightness boost a lift on the table alone. And Diatom's R36S port
 * (diatom/port/r36s.c) holding the same numbers, and the launcher's R36S file
 * naming this header. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/device/r36s_levels.h"
#include "../src/panelgamma.h"
#include "../src/boost.h"
#include "../src/eqdsp.h"

static int fails, checks;

static void ck(int cond, const char *fmt, ...)
{
	va_list ap;

	checks++;
	if (cond) return;
	fails++;
	fprintf(stderr, "FAIL: ");
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
}

/* A #define's number in a source file, -1 when it has none */
static long define_in(const char *path, const char *name)
{
	FILE *f = fopen(path, "r");
	char line[256], key[64];
	long v;

	if (!f) return -1;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, "#define %63s %ld", key, &v) == 2 && !strcmp(key, name)) {
			fclose(f);
			return v;
		}
	fclose(f);
	return -1;
}

/* A #define's text (its rest of the line), "" when none */
static void define_text(const char *path, const char *name, char *out, size_t n)
{
	FILE *f = fopen(path, "r");
	char line[512], key[64];
	int at;

	out[0] = '\0';
	if (!f) return;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, "#define %63s %n", key, &at) == 1 && !strcmp(key, name)) {
			snprintf(out, n, "%s", line + at);
			out[strcspn(out, "\r\n")] = '\0';
			break;
		}
	fclose(f);
}

static double db_of(long raw)   /* the codec's dB for a raw value: -95 dB to 0 dB, a line */
{
	return -95.0 + 95.0 * (double)raw / GAIN_RAW_MAX;
}

static void the_speaker(void)
{
	long p_top = define_in("src/device/pixel2_levels.h", "SPK_ATT_TOP");
	long p_bot = define_in("src/device/pixel2_levels.h", "SPK_ATT_BOTTOM");
	long old10 = GAIN_RAW_MAX - aout_level_to_raw(10, VOL_MAX, (int)p_top, (int)p_bot);
	long lo = 1000, hi = 0;
	int v;

	ck(p_top >= 0 && p_bot > p_top, "speaker: the Pixel 2's window read (%ld-%ld)", p_top, p_bot);
	ck(px2_gain_raw(0, 0) == 0, "speaker: position 0 is the cut, raw 0");
	ck(px2_gain_raw(20, 0) == old10,
	   "speaker: position 20 is the old window's position 10 (raw %ld), the loudest called safe; got %ld",
	   old10, px2_gain_raw(20, 0));
	ck(px2_gain_raw(20, 0) == 206, "speaker: top raw 206; got %ld", px2_gain_raw(20, 0));
	ck(px2_gain_raw(1, 0) == 114, "speaker: position 1 raw 114; got %ld", px2_gain_raw(1, 0));
	ck(SPK_ATT_BOTTOM - SPK_ATT_TOP == p_bot - p_top,
	   "speaker: the Pixel 2's span under the top (%ld steps); got %d", p_bot - p_top,
	   SPK_ATT_BOTTOM - SPK_ATT_TOP);
	for (v = 1; v < VOL_MAX; v++) {
		long d = px2_gain_raw(v + 1, 0) - px2_gain_raw(v, 0);

		ck(d > 0, "speaker: position %d louder than %d", v + 1, v);
		if (d < lo) lo = d;
		if (d > hi) hi = d;
	}
	ck(hi - lo <= 1, "speaker: even steps, %ld to %ld raw a press", lo, hi);
	ck(fabs((db_of(px2_gain_raw(20, 0)) - db_of(px2_gain_raw(1, 0))) / 19 - 1.8) < 0.1,
	   "speaker: about 1.8 dB a press, as the Pixel 2's; got %.2f",
	   (db_of(px2_gain_raw(20, 0)) - db_of(px2_gain_raw(1, 0))) / 19);
}

static void the_jack(void)
{
	long p_bot = define_in("src/device/pixel2_levels.h", "HP_ATT_BOTTOM");
	int v;

	ck(px2_gain_raw(0, 1) == 0, "jack: position 0 is the cut, raw 0");
	ck(HP_ATT_TOP == STOCK_ATT_CEIL, "jack: the top is the stock kernel's ceiling (%d); got %d",
	   STOCK_ATT_CEIL, HP_ATT_TOP);
	ck(px2_gain_raw(20, 1) == 237, "jack: top raw 237 (-6.75 dB); got %ld", px2_gain_raw(20, 1));
	ck(HP_ATT_BOTTOM == p_bot, "jack: the Pixel 2's EarPods floor (%ld); got %d", p_bot, HP_ATT_BOTTOM);
	ck(px2_gain_raw(1, 1) == 75, "jack: position 1 raw 75; got %ld", px2_gain_raw(1, 1));
	for (v = 1; v < VOL_MAX; v++)
		ck(px2_gain_raw(v + 1, 1) > px2_gain_raw(v, 1), "jack: position %d louder than %d", v + 1, v);
}

/* No window past the stock kernel's ceiling (ArkOS's "Playback Volume",
 * 0x12 to 0xff on DDAC_VOL, inverted: raw 237 here), and the boost's peak
 * no higher than the top's */
static void the_ceiling(void)
{
	int v, hp;
	double lim_db = 20 * log10(EQ_LIM_T / 32768.0);

	ck(STOCK_ATT_CEIL == 0x12, "ceiling: the stock kernel's minimum register 0x12; got %d", STOCK_ATT_CEIL);
	for (hp = 0; hp <= 1; hp++)
		for (v = 0; v <= VOL_MAX; v++)
			ck(px2_gain_raw(v, hp) <= GAIN_RAW_MAX - STOCK_ATT_CEIL,
			   "ceiling: %s position %d raw %ld, past the stock ceiling %d", hp ? "jack" : "speaker",
			   v, px2_gain_raw(v, hp), GAIN_RAW_MAX - STOCK_ATT_CEIL);
	ck(SPK_ATT_TOP > STOCK_ATT_CEIL, "ceiling: the speaker's top under the stock ceiling");
	/* The boost: software gain, then a limiter at EQ_LIM_T, under full scale */
	ck(lim_db < 0, "boost: the limiter's ceiling under full scale; got %.2f dB", lim_db);
	ck(BOOST_VOL_CELLS * BOOST_DB_CELL == 18, "boost: six cells of 3 dB, as every handheld; got %d dB",
	   BOOST_VOL_CELLS * BOOST_DB_CELL);
	ck(db_of(px2_gain_raw(20, 0)) + lim_db < db_of(px2_gain_raw(20, 0)),
	   "boost: the speaker's peak with every cell open under the top's full scale");
	ck(db_of(px2_gain_raw(20, 0)) + lim_db < db_of(GAIN_RAW_MAX - STOCK_ATT_CEIL) - 10,
	   "boost: the speaker's peak with every cell open (%.1f dB) over 10 dB under the stock "
	   "ceiling (%.1f dB)", db_of(px2_gain_raw(20, 0)) + lim_db, db_of(GAIN_RAW_MAX - STOCK_ATT_CEIL));
}

static void the_backlight(void)
{
	int i;

	ck(BRIGHT_MAX == 11, "backlight: twelve rungs; got %d", BRIGHT_MAX + 1);
	ck(bright_ladder[0] == BL_FLOOR && BL_FLOOR == 2,
	   "backlight: the lowest rung is the stock firmware's lowest, 2 (brightnessctl -n2); got %d",
	   bright_ladder[0]);
	ck(bright_ladder[BRIGHT_MAX] == 255, "backlight: the top rung 255, the table's top; got %d",
	   bright_ladder[BRIGHT_MAX]);
	for (i = 0; i < BRIGHT_MAX; i++) {
		double r = (double)bright_ladder[i + 1] / bright_ladder[i];

		ck(r >= 1.45 && r <= 1.7, "backlight: rung %d to %d an even ratio (1.45-1.7); got %.2f",
		   i, i + 1, r);
	}
	/* The gamma table dims none of them: the backlight lights from 2 itself */
	for (i = 0; i <= BRIGHT_MAX; i++) {
		int raw = panelgamma_raw_for(bright_ladder[i], BL_FLOOR);

		ck(raw >= PANELGAMMA_FLOOR, "backlight: rung %d (%d) dimmed by the table", i, bright_ladder[i]);
		ck(panelgamma_out(raw, 200) == 200, "backlight: rung %d's table passes code 200 as it is", i);
	}
	/* The Pixel 2's floor is the table's: its rungs under it dim, as before */
	ck(panelgamma_raw_for(9, PANELGAMMA_FLOOR) == 9 && panelgamma_raw_for(13, PANELGAMMA_FLOOR) == 13,
	   "backlight: on the Pixel 2's floor, 9 and 13 as they are");
	ck(panelgamma_raw_for(0, BL_FLOOR) == 0, "backlight: 0, the light off, as it is");
	ck(panelgamma_raw_for(1, BL_FLOOR) == 1, "backlight: under the R36S's floor, as it is");
	/* The brightness boost: a lift on the table, never more backlight */
	ck(BOOST_BRIGHT_CELLS == 3 && PANELGAMMA_LIFT_MAX >= BOOST_BRIGHT_CELLS,
	   "boost: three brightness cells, each a lift step the table has");
}

static void the_copies(void)
{
	static const char *const names[] = { "SPK_ATT_TOP", "SPK_ATT_BOTTOM", "HP_ATT_TOP", "HP_ATT_BOTTOM",
	                                     "RK_BL_FLOOR" };
	const long mine[] = { SPK_ATT_TOP, SPK_ATT_BOTTOM, HP_ATT_TOP, HP_ATT_BOTTOM, BL_FLOOR };
	char text[256], want[256] = "";
	size_t i, n = 0;

	for (i = 0; i < sizeof names / sizeof names[0]; i++)
		ck(define_in("diatom/port/r36s.c", names[i]) == mine[i],
		   "copies: Diatom's R36S port has %s %ld, as the launcher; got %ld",
		   names[i], mine[i], define_in("diatom/port/r36s.c", names[i]));
	ck(define_in("diatom/port/r36s.c", "RK_LEVELS") == 1, "copies: Diatom's R36S port has RK_LEVELS 1");
	for (i = 0; i <= (size_t)BRIGHT_MAX; i++)
		n += (size_t)snprintf(want + n, sizeof want - n, "%s%d", i ? ", " : "", bright_ladder[i]);
	define_text("diatom/port/r36s.c", "RK_BRIGHT_LADDER", text, sizeof text);
	ck(!strcmp(text, want), "copies: Diatom's R36S rungs \"%s\", as the launcher's \"%s\"", text, want);
	define_text("src/device/r36s.c", "RK_LEVELS_H", text, sizeof text);
	ck(!strcmp(text, "\"r36s_levels.h\""), "copies: src/device/r36s.c names r36s_levels.h; got %s", text);
}

int main(void)
{
	the_speaker();
	the_jack();
	the_ceiling();
	the_backlight();
	the_copies();
	if (fails) {
		fprintf(stderr, "check-r36s-levels: %d of %d failed\n", fails, checks);
		return 1;
	}
	printf("check-r36s-levels: %d checks passed (speaker raw %ld-%ld, jack %ld-%ld, rungs %d-%d)\n",
	       checks, px2_gain_raw(1, 0), px2_gain_raw(20, 0), px2_gain_raw(1, 1), px2_gain_raw(20, 1),
	       bright_ladder[0], bright_ladder[BRIGHT_MAX]);
	return 0;
}
