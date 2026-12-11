/* tools/zychord.h: MENU+START held a second fires once, in either order,
 * and again only after both are let go; and each handheld zyhome runs on
 * has its MENU and START from its own input table. Built with every
 * handheld's profile and build (config/handhelds, src/device/handhelds.h),
 * so a handheld whose payload carries zyhome is held here from the day it
 * is listed, or fails for want of its row in FACTS. */
#include <stdio.h>
#include <string.h>
#include "zychord.h"
#include "../src/device/profile.h"
#include "../src/device/build.h"
#include "../src/device/evcode.h"

static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

/* MENU's and START's codes, as each handheld's keys send them: one row for
 * each handheld whose payload carries zyhome (DEV_HELPER_ZYHOME in its
 * src/device/<id>_build.c). FUNCTION on the Pixel 2; MENU on the Brick and
 * the Smart Pro, FN on the R36S and the R36S Plus (the same pins) and M
 * on the BatleXP G350, all BTN_MODE; START BTN_START on all six (each from
 * its src/device/<id>_input.h's source) */
static const struct { const char *id; int menu, start; } FACTS[] = {
	{ "pixel2", EVC_BTN_TRIGGER_HAPPY1, EVC_BTN_START },
	{ "brick", EVC_BTN_MODE, EVC_BTN_START },
	{ "smartpro", EVC_BTN_MODE, EVC_BTN_START },
	{ "r36s", EVC_BTN_MODE, EVC_BTN_START },
	{ "g350", EVC_BTN_MODE, EVC_BTN_START },
	{ "r36splus", EVC_BTN_MODE, EVC_BTN_START },
};

/* Every handheld in config/handhelds, and every image's build */
#define ZY_ROW(id) &device_profile_##id,
static const device_profile *const HANDHELDS[] = { ZY_HANDHELDS(ZY_ROW) };
#undef ZY_ROW
#define ZY_ROW(id) &device_build_##id,
static const dev_build *const IMAGES[] = { ZY_IMAGES(ZY_ROW) };
#undef ZY_ROW

/* The build of the image `p` runs: its own, or for a handheld another's
 * image carries (a line "id image" in config/handhelds), the one its card
 * folder names; NULL for none */
static const dev_build *build_of(const device_profile *p)
{
	size_t i;

	for (i = 0; i < sizeof IMAGES / sizeof IMAGES[0]; i++)
		if (!strcmp(IMAGES[i]->id, p->id)) return IMAGES[i];
	for (i = 0; p->userdata && i < sizeof IMAGES / sizeof IMAGES[0]; i++)
		if (!strcmp(IMAGES[i]->id, p->userdata)) return IMAGES[i];
	return NULL;
}

/* The table's MENU and START are the codes it maps to them, and nothing
 * else it sends is either */
static void table(const char *name, const dev_input *in, int menu, int start)
{
	char m[96];
	int i, others = 0;

	snprintf(m, sizeof m, "%s: MENU is its table's code", name);
	CHECK(zychord_btn_of(in, menu) == ZC_MENU, m);
	snprintf(m, sizeof m, "%s: START is its table's code", name);
	CHECK(zychord_btn_of(in, start) == ZC_START, m);
	for (i = 0; i < in->n_keys; i++)
		if (in->keys[i].code != menu && in->keys[i].code != start &&
		    zychord_btn_of(in, in->keys[i].code) != ZC_NONE) others++;
	snprintf(m, sizeof m, "%s: no other key is MENU or START", name);
	CHECK(!others, m);
}

int main(void)
{
	zychord c;
	size_t i, j;
	int carried = 0;

	for (i = 0; i < sizeof HANDHELDS / sizeof HANDHELDS[0]; i++) {
		const device_profile *p = HANDHELDS[i];
		const dev_build *b = build_of(p);
		char m[192];
		bool found = false;

		snprintf(m, sizeof m, "%s (config/handhelds): no build of its own, and none its card folder names", p->id);
		CHECK(b != NULL, m);
		if (!b || !(b->helpers & DEV_HELPER_ZYHOME)) continue;
		carried++;
		for (j = 0; j < sizeof FACTS / sizeof FACTS[0]; j++) {
			if (strcmp(FACTS[j].id, p->id)) continue;
			found = true;
			table(p->id, &p->input, FACTS[j].menu, FACTS[j].start);
		}
		snprintf(m, sizeof m, "%s carries zyhome (src/device/%s_build.c) and has no row in tools/zyhome-check.c's "
		         "FACTS: give it its MENU and START codes", p->id, b->id);
		CHECK(found, m);
	}
	CHECK(carried > 0, "no handheld in config/handhelds carries zyhome: this check held no table");
	CHECK(zychord_btn_of(&device_profile_brick.input, EVC_BTN_THUMBL) == ZC_NONE &&
	      zychord_btn_of(&device_profile_brick.input, EVC_BTN_SELECT) == ZC_NONE,
	      "brick: F1 and SELECT are neither");
	CHECK(zychord_btn_of(&device_profile_pixel2.input, EVC_BTN_MODE) == ZC_NONE, "pixel2: BTN_MODE is not its MENU");

	zychord_init(&c);
	CHECK(!zychord_due(&c, 0), "nothing held");
	zychord_key(&c, true, true, 0);
	CHECK(!zychord_due(&c, 5000), "MENU alone never fires");
	CHECK(zychord_wait(&c, 5000) == -1, "MENU alone: no deadline");
	zychord_key(&c, false, true, 5000);
	CHECK(zychord_wait(&c, 5000) == ZYCHORD_HOLD_MS, "the deadline is a full hold away");
	CHECK(!zychord_due(&c, 5999), "not before a second");
	CHECK(zychord_due(&c, 6000), "fires at a second");
	CHECK(!zychord_due(&c, 9000), "once per hold");
	zychord_key(&c, false, false, 9100);
	zychord_key(&c, false, true, 9200);
	CHECK(!zychord_due(&c, 12000), "START let go and pressed again, MENU still held: no second fire");
	zychord_key(&c, false, false, 12100);
	zychord_key(&c, true, false, 12200);

	/* START first, then MENU */
	zychord_key(&c, false, true, 20000);
	zychord_key(&c, true, true, 20300);
	CHECK(!zychord_due(&c, 21200), "the hold counts from both down");
	CHECK(zychord_due(&c, 21300), "START then MENU fires");
	zychord_key(&c, true, false, 21400);
	zychord_key(&c, false, false, 21500);

	/* A quick press of both is a game's, not the way out */
	zychord_key(&c, true, true, 30000);
	zychord_key(&c, false, true, 30000);
	zychord_key(&c, false, false, 30400);
	CHECK(!zychord_due(&c, 32000), "a tap of both does nothing");
	zychord_key(&c, true, false, 30500);

	if (fails) return 1;
	printf("zyhome: chord ok, and MENU and START in the table of each of the %d handhelds that carry it\n", carried);
	return 0;
}
