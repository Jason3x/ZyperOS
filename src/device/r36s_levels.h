/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36S_LEVELS_H
#define ZYPEROS_R36S_LEVELS_H

/* The R36S's volume and brightness, as numbers: which window of the RK817's
 * control the twenty-one volume positions span on its speaker and on the
 * jack, and the backlight's rungs. The control, a USB-C DAC's and the
 * arithmetic are the Pixel 2's (src/device/rk817_levels.h): the same chip
 * and driver. The launcher's src/device/pixel2.c reads this in the R36S's
 * build (src/device/r36s.c's RK_LEVELS_H); Diatom's R36S port holds the same
 * numbers (diatom/port/r36s.c), checked by make check-r36s-levels.
 *
 * No SDL here, and nothing of the launcher's. */

/* THE SPEAKER. The R36S plays it on the codec's headphone output ("Playback
 * Mux" held at HP, plastron's board/r36s etc/default/jackswitch), through
 * an amplifier of its own: ROCKNIX plays it there too, and the stock
 * firmware holds "Playback Path" at SPK_HP. The Pixel 2's speaker window
 * (0-97) was set by ear for the Pixel 2's speaker, on the codec's own class D
 * output (jackswitch's SPK); the R36S's amplifier makes the same raw value
 * far louder, and raw 255 (0 dB) is far past what its speaker takes.
 * moroboshi69 on the R36S test build, board V21, the Pixel 2's window on it
 * (2026-11-30): "at 1 bar it is what should be about
 * 33% volume. at 10 bars it is at maximum safe volume". Position 10 was
 * attenuation 49 (raw 206, about -18 dB) and position 1 was 92 (raw 163),
 * 43 raw steps, 16 dB, under it: a third as loud, by the ear's rule of half
 * as loud for each 10 dB, as he heard it.
 *
 * So the top is attenuation 49, the loudest he called safe, and the window
 * is the Pixel 2's speaker window's 97 steps under it: the same 1.8 dB a
 * press and 34 dB from position 1 to 20, which the Pixel 2's players settled
 * on (1.0.6), so each press is as even to the ear as there. Position 1 is raw
 * 114, 34 dB under the top, as the Pixel 2's 163 is under its 255.
 *
 * The stock firmware's own ceiling is higher: its kernel's "Playback
 * Volume" (ArkOS's rk817_codec.c, the stock card's asound.state: range
 * 0-237, -95 dB to -6.75 dB) stops the same register 18 steps under its top,
 * attenuation 18 here (raw 237). The speaker's top is 31 steps, 11.6 dB, under
 * that. The volume boost past the top (src/boost.h, DESIGN.md 11.6) is
 * software gain with a limiter that keeps every peak under -1 dB of full
 * scale, so with it the speaker never gets more than the top gives a loud
 * game: never past attenuation 49.
 *
 * THE JACK. The Pixel 2's EarPods window (11-188, src/device/
 * pixel2_levels.h): the same codec, driver and headphone output. Its top is
 * held at the stock ceiling, attenuation 18 (raw 237, -6.75 dB), where the
 * Pixel 2's goes to 11: the stock firmware never drives this register past
 * it on any output, and the speaker shares the output, so a speaker that
 * plays on with a plug in gets no more than the stock firmware gives it.
 * Position 1 is raw 75, the Pixel 2's 76 to a step.
 *
 * Kept as ATTENUATION from 255 (rk817_levels.h says why). */
#define SPK_ATT_TOP    49     /* attenuation at position 20: moroboshi69's safe top */
#define SPK_ATT_BOTTOM 146    /* and at position 0: the Pixel 2's 97 steps under it */
#define HP_ATT_TOP     18     /* the stock kernel's ceiling */
#define HP_ATT_BOTTOM  188    /* the Pixel 2's EarPods floor */

/* The stock kernel's ceiling on this register, as attenuation: ArkOS's
 * "Playback Volume" is DDAC_VOLL/R from 0x12 to 0xff, inverted. No window's
 * top goes past it (make check-r36s-levels). */
#define STOCK_ATT_CEIL 18

#include "rk817_levels.h"

/* sysfs, 0-255, 0 dark. ZyperOS's R36S tree (ROCKNIX's rk3326-gameconsole-
 * r3xs.dtsi) has the PWM not inverted at 25 us and the brightness-levels
 * table one-to-one, 0 to 255, as the stock tree has it: no floor in the
 * table, as the Pixel 2's has at 17. The stock firmware's hotkeys step it
 * with brightnessctl -n2, 2 its lowest (its checkbrightonboot lights a panel
 * found under 2 at 45), and up to 255. So the rungs are equal ratios from 2
 * to 255, about 55% a step, since brightness reads in ratios: twelve, as on
 * the Pixel 2 and the Brick, whose ladder also starts at 2.
 *
 * BL_FLOOR is that lowest value. From it up the backlight makes the light
 * itself, so the display's gamma table dims nothing at any rung
 * (panelgamma_raw_for, src/panelgamma.h): it carries the Screen Colors, Night
 * Mode and the brightness boost's lift alone. The light dims to it before the
 * screen sleeps, as the Brick's dims to its lowest rung. */
#define BL_FLOOR 2
static const unsigned char bright_ladder[] __attribute__((unused)) = {
	2, 3, 5, 8, 12, 18, 28, 44, 68, 106, 164, 255
};
#define BRIGHT_MAX ((int)(sizeof bright_ladder / sizeof bright_ladder[0]) - 1)

#endif
