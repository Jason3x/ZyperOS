/* MENU+START, the way out of anything (tools/zyhome.c): the chord, apart
 * from the device, so tools/zyhome-check.c can drive it with made-up times.
 *
 * Both held together for ZYCHORD_HOLD_MS, in either order, fires once. It
 * fires again only after both are let go: a hand still on the buttons while
 * the home comes back is not a second press.
 *
 * HOME, on a handheld with a key of its own for it (the Brick Pro's,
 * IN_HOME in its table), fires as it goes down, once, and again only after
 * it is let go; MENU+START still works beside it. */
#ifndef ZYCHORD_H
#define ZYCHORD_H

#include <stdbool.h>

#include "../src/device/devinput.h"

#define ZYCHORD_HOLD_MS 1000

/* Which of the chord's two buttons a key code is on a handheld, by its
 * input table (src/device/<id>_input.h): the codes it maps to IN_MENU and
 * IN_START, whatever they are there; and HOME, the code it maps to IN_HOME */
typedef enum { ZC_NONE, ZC_MENU, ZC_START, ZC_HOME } zychord_btn;

static inline zychord_btn zychord_btn_of(const dev_input *in, int code)
{
	switch (dev_button_of_code(in, code)) {
	case IN_MENU:  return ZC_MENU;
	case IN_START: return ZC_START;
	case IN_HOME:  return ZC_HOME;
	default:       return ZC_NONE;
	}
}

typedef struct {
	bool menu, start;          /* down now */
	long since;                /* when both went down, or -1 */
	bool fired;                /* until both are up again */
	bool home, home_due;       /* HOME down now; its press not yet fired */
} zychord;

static inline void zychord_init(zychord *c)
{
	c->menu = c->start = false;
	c->since = -1;
	c->fired = false;
	c->home = c->home_due = false;
}

/* One button changed: MENU (is_menu) or START, down or up, at `now` */
static inline void zychord_key(zychord *c, bool is_menu, bool down, long now)
{
	if (is_menu) c->menu = down;
	else c->start = down;
	if (c->menu && c->start) {
		if (c->since < 0) c->since = now;
	} else {
		c->since = -1;
		if (!c->menu && !c->start) c->fired = false;
	}
}

/* HOME went down or up: its press is due once, until it is let go */
static inline void zychord_home(zychord *c, bool down)
{
	if (down && !c->home) c->home_due = true;
	c->home = down;
}

/* Whether the chord fires at `now`: true once per hold, and once per press
 * of HOME */
static inline bool zychord_due(zychord *c, long now)
{
	if (c->home_due) {
		c->home_due = false;
		return true;
	}
	if (c->fired || c->since < 0 || now - c->since < ZYCHORD_HOLD_MS) return false;
	c->fired = true;
	return true;
}

/* How long a poll may sleep before the chord can be due: -1 for no limit */
static inline int zychord_wait(const zychord *c, long now)
{
	long left;

	if (c->home_due) return 0;
	if (c->fired || c->since < 0) return -1;
	left = ZYCHORD_HOLD_MS - (now - c->since);
	return left < 0 ? 0 : (int)left;
}

#endif
