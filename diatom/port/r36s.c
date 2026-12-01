/* R36S port: the GKD Pixel 2's (port/pixel2.c), whose RK3326, Panfrost, KMS
 * flip thread, RK817 sound and levels it shares, with the R36S's keys as
 * ROCKNIX's R36S device tree sends them (the A cap BTN_EAST, the B cap
 * BTN_SOUTH, FN BTN_MODE) and its folder on the card. Its panel scans
 * 640x480 as it is seen, so pixel2.c's turn, which follows the panel's mode,
 * is none here. Its keys are the launcher's own table of them (ZyperOS's
 * src/device/r36s_input.h).
 *
 * Its two sticks (RK_STICKS): the joypad reports ABS_X, ABS_Y, ABS_RX and
 * ABS_RY, read as the RetroPad's analog sticks, and L3 and R3 as BTN_THUMBL
 * and BTN_THUMBR.
 *
 * No headphone jack read (RK_JACK 0): its device tree's line read "plugged"
 * whatever was in the jack on board R36S-V12, so the volume keeps the
 * speaker's window, as ZyperOS's launcher does (its src/device/r36s.c).
 *
 * No DDR ceiling (RK_DMC 0): its device tree leaves the DMC off, so there is
 * no /sys/class/devfreq/dmc to write. */
#define RK_PORT          "r36s"
#include "../../src/device/r36s_input.h"
#define RK_KEYS          R36S_KEYS
#define RK_STICKS        1
#define RK_JACK          0
#define RK_DMC           0

/* Its levels, ZyperOS's src/device/r36s_levels.h's, which says why each is
 * what it is (make check-r36s-levels holds the two the same): the speaker,
 * on the codec's headphone output through an amplifier of its own, topped
 * at the loudest a tester called safe and the Pixel 2's 97 steps under it;
 * the jack the Pixel 2's EarPods window, its top at the stock kernel's
 * ceiling; the backlight's rungs equal ratios from 2, where its one-to-one
 * table still lights, so the gamma table dims nothing. */
#define RK_LEVELS        1
#define SPK_ATT_TOP      49
#define SPK_ATT_BOTTOM   146
#define HP_ATT_TOP       18
#define HP_ATT_BOTTOM    188
#define RK_BRIGHT_LADDER 2, 3, 5, 8, 12, 18, 28, 44, 68, 106, 164, 255
#define RK_BL_FLOOR      2

#include "pixel2.c"
