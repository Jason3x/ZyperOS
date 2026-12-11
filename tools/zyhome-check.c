/* tools/zychord.h: MENU+START held a second fires once, in either order,
 * and again only after both are let go; HOME, where a handheld has it,
 * fires at its press, once a press; and each image zyhome runs on has its
 * MENU, START and HOME from its own input table */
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
		    zychord_btn_of(in, in->keys[i].code) != ZC_NONE && zychord_btn_of(in, in->keys[i].code) != ZC_HOME)
			others++;
	snprintf(m, sizeof m, "%s: no other key is MENU or START", name);
	CHECK(!others, m);
}

/* HOME is the code the table maps to it, `home`, or none at all (-1) */
static void home_key(const char *name, const dev_input *in, int home)
{
	char m[96];
	int i, homes = 0;

	for (i = 0; i < in->n_keys; i++)
		if (zychord_btn_of(in, in->keys[i].code) == ZC_HOME) homes += in->keys[i].code == home ? 1 : 2;
	snprintf(m, sizeof m, home < 0 ? "%s: no HOME" : "%s: HOME is its table's code, and only it", name);
	CHECK(homes == (home < 0 ? 0 : 1), m);
}

int main(void)
{
	zychord c;
	const dev_input px2 = PIXEL2_INPUT, brick = BRICK_INPUT, r36s = R36S_INPUT, g350 = G350_INPUT, sp = SMARTPRO_INPUT;
	const dev_input pro = BRICKPRO_INPUT;
	/* What each image's zyhome reads (mk/cross.mk: <ID>_IMAGE_INPUT) */
	const dev_input px2_img = PIXEL2_IMAGE_INPUT, brick_img = BRICK_IMAGE_INPUT, r36s_img = R36S_IMAGE_INPUT,
	                sp_img = SMARTPRO_IMAGE_INPUT;
	int i, j;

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
	/* The Brick Pro: the Brick's MENU and START, and HOME, KEY_HOMEPAGE,
	 * as TrimUI's pad sends it; no other handheld has a HOME */
	table("brickpro", &pro, EVC_BTN_MODE, EVC_BTN_START);
	home_key("brickpro", &pro, EVC_KEY_HOMEPAGE);
	home_key("pixel2", &px2, -1);
	home_key("brick", &brick, -1);
	home_key("r36s", &r36s, -1);
	home_key("smartpro", &sp, -1);
	/* The Brick's image carries the Brick Pro, so its Home reads the Brick
	 * Pro's HOME too, and every code of the Brick's own table is the same
	 * button there; every other image reads its own handheld's table */
	table("brick image", &brick_img, EVC_BTN_MODE, EVC_BTN_START);
	home_key("brick image", &brick_img, EVC_KEY_HOMEPAGE);
	for (i = 0; i < brick.n_keys; i++) {
		bool same = false;

		for (j = 0; j < brick_img.n_keys; j++)
			same |= brick_img.keys[j].code == brick.keys[i].code && brick_img.keys[j].b == brick.keys[i].b;
		CHECK(same, "brick image: every code of the Brick's own table, the same button");
	}
	CHECK(px2_img.keys == px2.keys && r36s_img.keys == r36s.keys && sp_img.keys == sp.keys,
	      "the Pixel 2's, the R36S's and the Smart Pro's images: their own table");

	/* HOME fires at its press, once, and again after it is let go */
	zychord_init(&c);
	zychord_home(&c, true);
	CHECK(zychord_wait(&c, 100) == 0, "HOME down: due at once");
	CHECK(zychord_due(&c, 100), "HOME down fires");
	CHECK(!zychord_due(&c, 5000), "HOME held: once");
	zychord_home(&c, true);
	CHECK(!zychord_due(&c, 5100), "HOME's repeat is no second press");
	zychord_home(&c, false);
	CHECK(!zychord_due(&c, 5200), "HOME let go: nothing");
	zychord_home(&c, true);
	CHECK(zychord_due(&c, 5300), "HOME pressed again fires again");
	zychord_home(&c, false);

	zychord_init(&c);
	CHECK(!zychord_due(&c, 0), "nothing held");
	CHECK(zychord_wait(&c, 0) == -1, "nothing held: no deadline");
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
	printf("zyhome: chord ok\n");
	return 0;
}
