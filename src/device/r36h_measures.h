/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36H_MEASURES_H
#define ZYPEROS_R36H_MEASURES_H

/* The R36H's measures, in millimetres from the body's middle (x right, z
 * up; a depth from the middle of its thickness, the front negative): the
 * one place its drawing (r36h_model.c) and its art (src/tourdevice.c,
 * LAND_R36H) read them from. Each says where it comes from; the GUESSED
 * block at the end is what no picture showed well enough, and a volunteer
 * with calipers replaces a number there and says so beside it.
 *
 * Tape: an inch tape on a tester's unit, along its length (5.95 in, the
 * tape's start past the far end), across its height (2.90 in, the same),
 * and its thickness with the hook on the face (0.65 in). A maker's listing
 * says 145 x 69 x 16; the tape is taken.
 * Front: the same unit straight down from above, its body 2540 px long
 * (16.8 px a mm, 2.05 for its length over its height, as the tape's), not
 * quite square-on: a place here may be 1.5 mm out.
 * Top: its top edge straight on, scaled by its length (14.8 px a mm). */

/* ---- Tape ------------------------------------------------------------- */
#define R36H_BODY_W     151.0f
#define R36H_BODY_H      73.7f
#define R36H_DEPTH       16.6f

/* ---- Front ------------------------------------------------------------ */
/* The glass, the black of it, 79.9 x 62.1 about the middle */
#define R36H_GLASS_W     80.0f
#define R36H_GLASS_H     62.0f
#define R36H_GLASS_Z      0.0f
/* The keys' rows either side of the glass: the left stick level with
 * A B X Y's middle, the d-pad level with the right stick (each pair's
 * mean: +10.3 and +10.2, -17.8 and -18.3), all four 60.0 out (59.7 to
 * 60.2) */
#define R36H_KEYS_X      60.0f
#define R36H_ROW_HI_Z    10.3f
#define R36H_ROW_LO_Z   -18.0f
/* The d-pad, 23.4 across (23.7 and 23.0), its arms 7.5 wide (7.8, 7.2) */
#define R36H_DPAD_R      11.7f
#define R36H_DPAD_ARM     3.75f
/* A B X Y about their middle, each 8.45 from it (8.5 across, 8.4 up) */
#define R36H_FACE_D       8.45f
/* SELECT and START, near-square keys in the top corners: 6.8 x 4.9, at
 * -50.6 and +50.1, 27.6 and 27.5 up */
#define R36H_SELSTART_X  50.3f
#define R36H_SELSTART_Z  27.6f
#define R36H_SELSTART_W   6.8f
#define R36H_SELSTART_H   4.9f
/* The sticks' wells, the light rings of the case round them: 22.4 and
 * 24.4 across */
#define R36H_STICK_WELL  11.5f

/* ---- Top (as the front faces you, left to right) ------------------------ */
/* L1 and R1 outside, round the corners, 12.5 and 11.8 wide at -69.3 and
 * +70.3; L2 and R2 inside them, 9.4 and 9.8 wide at -55.3 and +56.2: each
 * pair's mean either side */
#define R36H_L1_X        69.8f
#define R36H_L1_R         6.1f
#define R36H_L2_X        55.8f
#define R36H_L2_R         4.8f
/* POWER and RESET left of the middle, VOL- and VOL+ right of it, pills */
#define R36H_POWER_X    -31.5f
#define R36H_POWER_R      4.2f
#define R36H_RESET_X    -19.6f
#define R36H_RESET_R      4.05f
#define R36H_VOLDN_X     22.9f
#define R36H_VOLUP_X     34.3f
#define R36H_VOL_R        2.85f
/* The shoulders 9.1 deep across the edge, the pills 3.7, each about its
 * middle */
#define R36H_SHOULDER_D   9.1f
#define R36H_PILL_D       3.7f

/* ---- GUESSED ------------------------------------------------------------ */
/* Not measured: the lit screen (the R36S's panels, so its 70 x 52.5,
 * centred in the glass); the body's corners (6.0 on the front photo, its
 * curve only); the face keys' caps (8.0 across: 7.5 on their tops, 8.6
 * with the side the photo shows); the sticks' caps (13.5 across: 12.2 on
 * the top, 15.8 with the side); how far the top keys stand out of the
 * edge (the Smart Pro's: 1.0 for the shoulders, 0.8 for the pills) */
#define R36H_SCREEN_W    70.0f
#define R36H_SCREEN_H    52.5f
#define R36H_CORNER       6.0f
#define R36H_FACE_R       4.0f
#define R36H_STICK_CAP    6.75f
#define R36H_SHOULDER_RISE 1.0f
#define R36H_PILL_RISE    0.8f

#endif
