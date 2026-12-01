/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdbool.h>

#include "db.h"

/* Each stick direction's calibration (T-68): a stick's two halves reach
 * different lengths on each unit (an R36S-V21, 2026-12-01: X -1304..1800,
 * RX -1800..1230 of -1800..1800 at the board's gain), so a game read the
 * short side as a part push. The joypad driver scales each direction by a
 * gain of its own (plastron's kernel patch 8-px2-joypad-stick-tuning, the
 * files abs_{x,y,rx,ry}_{neg,pos}_tuning), so every program reading the
 * pad gets what the driver gives: the calibration measures how far each
 * direction reaches at gain 100 and keeps that reach in the handheld's
 * database ("stick.x.neg"...), and the launcher writes the gains at each
 * start. Nothing stored, nothing written: the device tree's gains, as
 * before. */

#define STICKCAL_DIRS 8
#define STICKCAL_FULL 1800   /* the driver's full scale each way */
/* Of a direction's furthest point, the share that meets full scale: a push
 * to the edge seldom comes back to the very furthest point measured, so
 * 2% of travel is kept spare, as muOS's joycal keeps (its 0.02 margin) */
#define STICKCAL_KEEP 98

/* Direction i (0..7): x neg, x pos, y neg, y pos, rx neg, rx pos, ry neg,
 * ry pos, as the input device reports them */
const char *stickcal_name(int i);   /* "abs_x_neg" */
const char *stickcal_key(int i);    /* "stick.x.neg" */

/* The driver's gain, in percent, for a reach measured at gain 100: 0 when
 * it would fall outside the 1..1000 the driver takes */
int stickcal_gain(int reach);

/* The folder holding the driver's files ("" when no joypad has them: no
 * sticks), found once */
const char *stickcal_dir(void);

/* The gains of the reaches d keeps, written into dir's files (NULL:
 * stickcal_dir()); how many were written */
int stickcal_apply(db *d, const char *dir);

/* Every direction at gain 100, for the calibration to measure; how many
 * written */
int stickcal_measure(const char *dir);
