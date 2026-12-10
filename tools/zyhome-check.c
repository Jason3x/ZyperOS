/* tools/zychord.h: MENU+START held a second fires once, in either order,
 * and again only after both are let go; and each handheld zyhome runs on
 * has its MENU and START from its own input table */
#include <stdio.h>
#include "zychord.h"
#include "../src/device/pixel2_input.h"
#include "../src/device/brick_input.h"
#include "../src/device/r36s_input.h"
#include "../src/device/g350_input.h"
#include "../src/device/smartpro_input.h"

static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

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
	const dev_input px2 = PIXEL2_INPUT, brick = BRICK_INPUT, r36s = R36S_INPUT, g350 = G350_INPUT, sp = SMARTPRO_INPUT;

	/* FUNCTION on the Pixel 2; MENU on the Brick, FN on the R36S and M on the
	 * G350, all BTN_MODE; START is BTN_START on all */
	table("pixel2", &px2, EVC_BTN_TRIGGER_HAPPY1, EVC_BTN_START);
	table("brick", &brick, EVC_BTN_MODE, EVC_BTN_START);
	table("r36s", &r36s, EVC_BTN_MODE, EVC_BTN_START);
	table("g350", &g350, EVC_BTN_MODE, EVC_BTN_START);
	table("smartpro", &sp, EVC_BTN_MODE, EVC_BTN_START);
	CHECK(zychord_btn_of(&brick, EVC_BTN_THUMBL) == ZC_NONE && zychord_btn_of(&brick, EVC_BTN_SELECT) == ZC_NONE,
	      "brick: F1 and SELECT are neither");
	CHECK(zychord_btn_of(&px2, EVC_BTN_MODE) == ZC_NONE, "pixel2: BTN_MODE is not its MENU");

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

	/* The MENU Button (src/menubutton.h): R3's press is MENU, START too */
	CHECK(zychord_btn_of_as(&r36s, EVC_BTN_THUMBR, IN_R3) == ZC_MENU, "r36s, MENU Button R3: R3 is MENU");
	CHECK(zychord_btn_of_as(&r36s, EVC_BTN_THUMBL, IN_R3) == ZC_NONE, "r36s, MENU Button R3: L3 is not");
	CHECK(zychord_btn_of_as(&r36s, EVC_BTN_MODE, IN_R3) == ZC_MENU, "r36s, MENU Button R3: FN still is");
	CHECK(zychord_btn_of_as(&r36s, EVC_BTN_THUMBL, IN_L3) == ZC_MENU, "r36s, MENU Button L3: L3 is MENU");
	CHECK(zychord_btn_of_as(&r36s, EVC_BTN_SELECT, IN_NONE) == ZC_NONE, "no MENU Button: SELECT is nothing here");
	CHECK(zychord_btn_of_as(&px2, EVC_BTN_SELECT, IN_SELECT) == ZC_SELECT &&
	      zychord_btn_of_as(&px2, EVC_BTN_SOUTH, IN_SELECT) == ZC_OTHER,
	      "pixel2, MENU Button SELECT held: SELECT is SELECT, a face button another's");
	zychord_init(&c);
	zychord_key(&c, true, true, 40000);   /* R3 down, as MENU */
	zychord_key(&c, false, true, 40100);
	CHECK(zychord_due(&c, 41100), "R3 as MENU, then START: Home");
	zychord_key(&c, true, false, 41200);
	zychord_key(&c, false, false, 41300);

	/* SELECT held a second, then START held a second: Home */
	zychord_init(&c);
	zychord_select(&c, true, 50000);
	CHECK(zychord_wait(&c, 50000) == ZYCHORD_HOLD_MS, "SELECT down: woken at the hold");
	CHECK(!zychord_due(&c, 50999), "SELECT held: not MENU before the second");
	CHECK(!zychord_due(&c, 51000) && c.menu, "SELECT held a second: MENU, held");
	zychord_key(&c, false, true, 51100);
	CHECK(!zychord_due(&c, 52099), "then START: not before START's second");
	CHECK(zychord_due(&c, 52100), "SELECT held, then START held a second: Home");
	zychord_key(&c, false, false, 52200);
	zychord_select(&c, false, 52300);
	CHECK(!c.menu, "SELECT let go: MENU let go");

	/* SELECT and START together: the lock's Hold to Unlock, never Home */
	zychord_init(&c);
	zychord_select(&c, true, 60000);
	zychord_key(&c, false, true, 60040);
	CHECK(!zychord_due(&c, 63000) && !c.menu, "SELECT+START together held: no MENU, no Home");
	zychord_key(&c, false, false, 63100);
	zychord_select(&c, false, 63100);

	/* START first, then SELECT: no hold */
	zychord_init(&c);
	zychord_key(&c, false, true, 70000);
	zychord_select(&c, true, 70100);
	CHECK(!zychord_due(&c, 72000), "START then SELECT: no MENU, no Home");
	zychord_key(&c, false, false, 72100);
	zychord_select(&c, false, 72100);

	/* A hotkey under SELECT (SELECT+R1) first: no MENU however long */
	zychord_init(&c);
	zychord_select(&c, true, 80000);
	zychord_other(&c);
	CHECK(!zychord_due(&c, 82000) && !c.menu, "SELECT+R1 first, held on: no MENU");
	zychord_select(&c, false, 82100);

	if (fails) return 1;
	printf("zyhome: chord ok\n");
	return 0;
}
