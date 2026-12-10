/* SPDX-License-Identifier: GPL-2.0 */
/* make check-brick-pad's run of brick-pad.c itself (the Brick kernel's
 * patches 0009, 0010, 0039, 0043 and 0057, applied by
 * plastron/scripts/brick-pad-check.py) on a computer: its probe on the
 * Brick's and the Brick Pro's device tree nodes as dtc compiles them
 * (nodes.h, which the script writes), its keys and sticks polls against a
 * stand-in for the pins and the I2C bus, its gains in sysfs, its suspend and
 * resume. The kernel's API is kstub.h's; each call lands here. */
#include <stdarg.h>

#include "kstub.h"
#include "nodes.h"

static int fails, checks;
#define CK(c, ...) do { checks++; if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* ---- the world the driver sees ---- */

static const struct knode *g_node;           /* the brick-pad node */
static struct device_node g_np = { "brick-pad" }, g_bus_np = { "twi3" };
static int g_level[256];                      /* each pin: 1 up, 0 a press */
static bool g_requested[256];
static u32 g_pio[0x400 / 4];
static struct i2c_adapter g_bus = { "twi3" };
static bool g_bus_there = true, g_bus_got, g_bus_put;
/* Each converter's reading, X and Y, as the four bytes give them, or a
 * failure */
static struct { u16 addr; u8 bytes[4]; bool fail; int reads; } g_conv[2] = { { 0x29 }, { 0x28 } };
static int g_bad_msgs;
static char g_log[4096];

static bool g_registered;
static struct input_dev g_input;
static bool g_key_cap[0x300];
static struct { bool set; int min, max, fuzz, flat; } g_abs[8];
static int g_key[0x300], g_absv[8], g_syncs;
static bool g_abs_seen[8];
static bool g_key_seen[0x300];

static const struct attribute_group *g_group;

struct workqueue_struct sfw = { "system_freezable_wq" }, sw = { "system_wq" };
struct workqueue_struct *system_freezable_wq = &sfw, *system_wq = &sw;
static struct delayed_work *g_work[4];
static int g_nwork;

static int g_mutex_held;

struct platform_driver *kstub_driver;

void kstub_log(const char *fmt, ...)
{
	va_list ap;
	size_t at = strlen(g_log);

	va_start(ap, fmt);
	vsnprintf(g_log + at, sizeof g_log - at, fmt, ap);
	va_end(ap);
}

/* ---- memory: freed at the end of each probe's case ---- */
static void *g_mem[64];
static int g_nmem;
static void (*g_action)(void *);
static void *g_action_data;

void *devm_kzalloc(struct device *d, size_t n, gfp_t f)
{
	(void)d; (void)f;
	return g_mem[g_nmem++] = calloc(1, n);
}

void *devm_kcalloc(struct device *d, size_t n, size_t s, gfp_t f)
{
	return devm_kzalloc(d, n * s, f);
}

int devm_add_action_or_reset(struct device *d, void (*fn)(void *), void *data)
{
	(void)d;
	g_action = fn;
	g_action_data = data;
	return 0;
}

int sysfs_create_group(struct kobject *k, const struct attribute_group *g)
{
	(void)k;
	g_group = g;
	return 0;
}

void sysfs_remove_group(struct kobject *k, const struct attribute_group *g)
{
	(void)k;
	if (g == g_group) g_group = NULL;
}

/* ---- the tree, from nodes.h ---- */
static const struct kprop *prop(const char *name)
{
	int i;

	for (i = 0; g_node && i < g_node->n; i++)
		if (!strcmp(g_node->p[i].name, name)) return &g_node->p[i];
	return NULL;
}

struct device_node *of_parse_phandle(const struct device_node *n, const char *name, int i)
{
	const struct kprop *p = prop(name);

	(void)n;
	return p && i == 0 && p->n == 1 ? &g_bus_np : NULL;
}

int of_property_read_u32_array(const struct device_node *n, const char *name, u32 *out, size_t count)
{
	const struct kprop *p = prop(name);

	(void)n;
	if (!p) return -EINVAL;
	if ((size_t)p->n < count) return -EOVERFLOW;
	memcpy(out, p->v, count * sizeof *out);
	return 0;
}

int of_property_read_u32(const struct device_node *n, const char *name, u32 *out)
{
	return of_property_read_u32_array(n, name, out, 1);
}

int of_property_read_u32_index(const struct device_node *n, const char *name, u32 i, u32 *out)
{
	const struct kprop *p = prop(name);

	(void)n;
	if (!p || (int)i >= p->n) return -EINVAL;
	*out = p->v[i];
	return 0;
}

int of_property_read_string_index(const struct device_node *n, const char *name, int i, const char **out)
{
	const struct kprop *p = prop(name);

	(void)n;
	if (!p || i >= p->ns) return -EINVAL;
	*out = p->s[i];
	return 0;
}

bool of_property_read_bool(const struct device_node *n, const char *name)
{
	(void)n;
	return prop(name) != NULL;
}

int of_property_count_u32_elems(const struct device_node *n, const char *name)
{
	const struct kprop *p = prop(name);

	(void)n;
	return p ? p->n : -EINVAL;
}

/* key-gpios: <&pio bank pin mux pull drive data> each, seven cells */
int of_gpio_named_count(struct device_node *n, const char *name)
{
	const struct kprop *p = prop(name);

	(void)n;
	return p ? p->n / 7 : -ENOENT;
}

int of_get_named_gpio_flags(struct device_node *n, const char *name, int i, enum of_gpio_flags *flags)
{
	const struct kprop *p = prop(name);
	const u32 *c;
	struct gpio_config *cfg = (struct gpio_config *)flags;

	(void)n;
	if (!p || i >= p->n / 7) return -EINVAL;
	c = &p->v[i * 7];
	/* sunxi_pinctrl_gpio_of_xlate: the config after the phandle's cells */
	if (cfg) {
		cfg->gpio = c[1] * 32 + c[2];
		cfg->mul_sel = c[3];
		cfg->pull = c[4];
		cfg->drv_level = c[5];
		cfg->data = c[6];
	}
	return (int)(c[1] * 32 + c[2]);
}

/* ---- pins and registers ---- */
int devm_gpio_request_one(struct device *d, unsigned gpio, unsigned long flags, const char *label)
{
	(void)d; (void)label;
	if (gpio >= 256 || g_requested[gpio] || flags != GPIOF_IN) return -EBUSY;
	g_requested[gpio] = true;
	return 0;
}

int gpio_get_value(unsigned gpio)
{
	return gpio < 256 && g_requested[gpio] ? g_level[gpio] : -1;
}

void __iomem *ioremap(unsigned long phys, size_t size)
{
	return phys == 0x0300b000 && size <= sizeof g_pio ? g_pio : NULL;
}

void iounmap(void __iomem *p) { (void)p; }

/* The pin's two bits of its bank's pull register (the A133's PIO: banks
 * 0x24 apart, PULL0 at 0x1c) */
static unsigned pull_of(int gpio)
{
	const int bank = gpio / 32, pin = gpio % 32;

	return g_pio[(bank * 0x24 + 0x1c + (pin / 16) * 4) / 4] >> ((pin % 16) * 2) & 3u;
}

/* ---- I2C ---- */
int i2c_transfer(struct i2c_adapter *a, struct i2c_msg *m, int n)
{
	int s;

	for (s = 0; s < 2; s++) {
		if (a != &g_bus || n != 2 || m[0].addr != g_conv[s].addr) continue;
		/* the register written, then four bytes read, as TrimUI's daemon
		 * does (I2C_RDWR) */
		if (m[0].flags != 0 || m[0].len != 1 || m[0].buf[0] != BRICKPAD_REG || m[1].addr != m[0].addr ||
		    m[1].flags != I2C_M_RD || m[1].len != 4) {
			g_bad_msgs++;
			return -EINVAL;
		}
		g_conv[s].reads++;
		if (g_conv[s].fail) return -ETIMEDOUT;
		memcpy(m[1].buf, g_conv[s].bytes, 4);
		return 2;
	}
	g_bad_msgs++;
	return -ENXIO;
}

struct i2c_adapter *of_get_i2c_adapter_by_node(struct device_node *n)
{
	if (n != &g_bus_np || !g_bus_there) return NULL;
	g_bus_got = true;
	return &g_bus;
}

void i2c_put_adapter(struct i2c_adapter *a)
{
	if (a == &g_bus) g_bus_put = true;
}

static void reading(int s, unsigned x, unsigned y)
{
	g_conv[s].bytes[0] = (u8)(x >> 8);
	g_conv[s].bytes[1] = (u8)x;
	g_conv[s].bytes[2] = (u8)(y >> 8);
	g_conv[s].bytes[3] = (u8)y;
}

/* ---- input ---- */
struct input_dev *devm_input_allocate_device(struct device *d)
{
	(void)d;
	memset(&g_input, 0, sizeof g_input);
	return &g_input;
}

int input_register_device(struct input_dev *i)
{
	g_registered = i == &g_input;
	return 0;
}

void input_set_capability(struct input_dev *i, unsigned type, unsigned code)
{
	(void)i;
	if (type == EV_KEY && code < 0x300) g_key_cap[code] = true;
}

void input_set_abs_params(struct input_dev *i, unsigned axis, int min, int max, int fuzz, int flat)
{
	(void)i;
	if (axis < 8) {
		g_abs[axis].set = true;
		g_abs[axis].min = min;
		g_abs[axis].max = max;
		g_abs[axis].fuzz = fuzz;
		g_abs[axis].flat = flat;
	}
}

void input_report_key(struct input_dev *i, unsigned code, int value)
{
	(void)i;
	CK(g_mutex_held == 1, "a key reported inside the report lock");
	if (code < 0x300) {
		g_key[code] = value;
		g_key_seen[code] = true;
	}
}

void input_report_abs(struct input_dev *i, unsigned code, int value)
{
	(void)i;
	CK(g_mutex_held == 1, "an axis reported inside the report lock");
	if (code < 8) {
		g_absv[code] = value;
		g_abs_seen[code] = true;
	}
}

void input_sync(struct input_dev *i)
{
	(void)i;
	g_syncs++;
}

/* ---- work ---- */
bool queue_delayed_work(struct workqueue_struct *wq, struct delayed_work *w, unsigned long delay)
{
	int i;

	for (i = 0; i < g_nwork && g_work[i] != w; i++) ;
	if (i == g_nwork && g_nwork < 4) g_work[g_nwork++] = w;
	if (w->pending) return false;
	w->pending = true;
	w->wq = wq;
	w->delay = delay;
	return true;
}

bool cancel_delayed_work_sync(struct delayed_work *w)
{
	const bool was = w->pending;

	w->pending = false;
	return was;
}

/* Every pending work once, as its workqueue would after its delay */
static void run_work(void)
{
	struct delayed_work *due[4];
	int i, n = 0;

	for (i = 0; i < g_nwork; i++)
		if (g_work[i]->pending) due[n++] = g_work[i];
	for (i = 0; i < n; i++) {
		due[i]->pending = false;
		due[i]->fn(&due[i]->work);
	}
}

static int pending(unsigned long *delay, bool *freezable)
{
	int i, n = 0;

	for (i = 0; i < g_nwork; i++)
		if (g_work[i]->pending) {
			n++;
			if (delay) delay[n - 1] = g_work[i]->delay;
			if (freezable) freezable[n - 1] = g_work[i]->wq == system_freezable_wq;
		}
	return n;
}

void mutex_lock(struct mutex *m) { m->held++; g_mutex_held++; }
void mutex_unlock(struct mutex *m) { m->held--; g_mutex_held--; }

/* ---- the driver ---- */
#include "brick-pad.c"

static struct platform_device g_pdev;

static void reset(const struct knode *node)
{
	int i;

	for (i = 0; i < g_nmem; i++) free(g_mem[i]);
	g_nmem = 0;
	g_node = node;
	for (i = 0; i < 256; i++) g_level[i] = 1;
	memset(g_requested, 0, sizeof g_requested);
	memset(g_pio, 0, sizeof g_pio);
	memset(g_key_cap, 0, sizeof g_key_cap);
	memset(g_abs, 0, sizeof g_abs);
	memset(g_key, 0, sizeof g_key);
	memset(g_absv, 0, sizeof g_absv);
	memset(g_abs_seen, 0, sizeof g_abs_seen);
	memset(g_key_seen, 0, sizeof g_key_seen);
	g_syncs = 0;
	g_registered = false;
	g_group = NULL;
	g_nwork = 0;
	g_bus_got = g_bus_put = false;
	g_bus_there = true;
	g_bad_msgs = 0;
	g_log[0] = '\0';
	g_action = NULL;
	for (i = 0; i < 2; i++) {
		g_conv[i].fail = false;
		g_conv[i].reads = 0;
	}
	memset(&g_pdev, 0, sizeof g_pdev);
	g_pdev.dev.of_node = &g_np;
}

/* The sysfs file `name`'s show and store */
static struct device_attribute *attr(const char *name)
{
	int i;

	for (i = 0; g_group && g_group->attrs[i]; i++)
		if (!strcmp(g_group->attrs[i]->name, name))
			return container_of(g_group->attrs[i], struct device_attribute, attr);
	return NULL;
}

static int show(const char *name)
{
	char buf[64] = "";
	struct device_attribute *a = attr(name);

	return a && a->show(&g_pdev.dev, a, buf) > 0 ? atoi(buf) : -1;
}

static long store(const char *name, const char *text)
{
	struct device_attribute *a = attr(name);

	return a ? a->store(&g_pdev.dev, a, text, strlen(text)) : -999;
}

/* One stick frame through the poll: the left and the right converters' X
 * and Y, then the sticks' work run once */
static void frame(unsigned lx, unsigned ly, unsigned rx, unsigned ry)
{
	reading(0, lx, ly);
	reading(1, rx, ry);
	memset(g_abs_seen, 0, sizeof g_abs_seen);
	run_work();
}

static void the_brick(void)
{
	int i, codes = 0, err;
	unsigned long delay[4];
	bool freezable[4];

	printf("the Brick's node:\n");
	reset(&NODE_BRICK);
	err = kstub_driver->probe(&g_pdev);
	CK(err == 0, "it probes (%d: %s)", err, g_log);
	CK(g_registered && !strcmp(g_input.name, "Brick Gamepad") && !strcmp(g_input.phys, "brick-pad/input0") &&
	   g_input.id.bustype == BUS_HOST, "the same input device as before: Brick Gamepad, brick-pad/input0, BUS_HOST");
	for (i = 0; i < 0x300; i++) codes += g_key_cap[i];
	CK(codes == BRICK_N, "its %d keys' codes and no other (%d)", BRICK_N, codes);
	for (i = 0; i < BRICK_N; i++) {
		CK(g_key_cap[BRICK_KEYS[i].code] && g_requested[BRICK_KEYS[i].gpio], "%s: pin %d, code 0x%x",
		   BRICK_KEYS[i].name, BRICK_KEYS[i].gpio, BRICK_KEYS[i].code);
		CK(pull_of(BRICK_KEYS[i].gpio) == 1, "%s: pin %d pulled up", BRICK_KEYS[i].name, BRICK_KEYS[i].gpio);
	}
	for (i = 0; i < 8; i++) CK(!g_abs[i].set, "no axis (%d)", i);
	CK(!g_group && !g_bus_got, "no sticks: no gain files, no I2C bus");
	CK(pending(delay, freezable) == 1 && delay[0] == 0 && freezable[0], "the keys' poll queued, freezable, now");
	run_work();
	CK(g_syncs == 1 && pending(delay, freezable) == 1 && delay[0] == 10 && freezable[0],
	   "a poll reports a frame and comes again in 10 ms, freezable");
	for (i = 0; i < BRICK_N; i++) CK(g_key_seen[BRICK_KEYS[i].code] && g_key[BRICK_KEYS[i].code] == 0, "%s up", BRICK_KEYS[i].name);
	g_level[BRICK_KEYS[0].gpio] = 0;
	run_work();
	CK(g_key[BRICK_KEYS[0].code] == 1 && g_key[BRICK_KEYS[1].code] == 0, "%s's pin low: its press", BRICK_KEYS[0].name);
	g_level[BRICK_KEYS[0].gpio] = 1;
	run_work();
	CK(g_key[BRICK_KEYS[0].code] == 0, "and up again");
	CK(kstub_driver->driver.pm->suspend(&g_pdev.dev) == 0 && pending(NULL, NULL) == 0, "suspend: no poll left");
	CK(kstub_driver->driver.pm->resume(&g_pdev.dev) == 0 && pending(delay, freezable) == 1 && delay[0] == 0 &&
	   freezable[0], "resume: the keys' poll again, now");
	CK(kstub_driver->remove(&g_pdev) == 0 && pending(NULL, NULL) == 0, "removed: no poll left");
	CK(!strcmp(kstub_driver->driver.name, "brick-pad") &&
	   !strcmp(kstub_driver->driver.of_match_table[0].compatible, "zyperos,brick-pad"),
	   "the driver brick-pad, for compatible zyperos,brick-pad");
}

static void the_brick_pro(void)
{
	int i, codes = 0, err;
	unsigned long delay[4];
	bool freezable[4];
	static const unsigned AX[4] = { ABS_X, ABS_Y, ABS_RX, ABS_RY };

	printf("the Brick Pro's node:\n");
	reset(&NODE_BRICKPRO);
	/* Where the sticks rest as the driver starts: the left at 2048 both
	 * ways, the right a little off */
	reading(0, 2048, 2048);
	reading(1, 2000, 2100);
	err = kstub_driver->probe(&g_pdev);
	CK(err == 0, "it probes (%d: %s)", err, g_log);
	for (i = 0; i < 0x300; i++) codes += g_key_cap[i];
	CK(codes == BRICKPRO_N, "its %d keys' codes and no other (%d)", BRICKPRO_N, codes);
	for (i = 0; i < BRICKPRO_N; i++)
		CK(g_key_cap[BRICKPRO_KEYS[i].code] && g_requested[BRICKPRO_KEYS[i].gpio] && pull_of(BRICKPRO_KEYS[i].gpio) == 1,
		   "%s: pin %d pulled up, code 0x%x", BRICKPRO_KEYS[i].name, BRICKPRO_KEYS[i].gpio, BRICKPRO_KEYS[i].code);
	for (i = 0; i < 4; i++)
		CK(g_abs[AX[i]].set && g_abs[AX[i]].min == -1800 && g_abs[AX[i]].max == 1800 && g_abs[AX[i]].fuzz == 7 &&
		   g_abs[AX[i]].flat == 0, "axis %u: -1800..1800, fuzz 7, no flat", AX[i]);
	CK(g_bus_got && g_conv[0].reads == 1 && g_conv[1].reads == 1 && !g_bad_msgs,
	   "each converter read once at the start, for its middle, as TrimUI's daemon reads it");
	CK(g_group != NULL, "the gain files");
	CK(pending(delay, freezable) == 2 && delay[0] == 0 && delay[1] == 0 && freezable[0] && freezable[1],
	   "both polls queued, freezable, now");
	run_work();
	CK(pending(delay, freezable) == 2 && freezable[0] && freezable[1] &&
	   ((delay[0] == 10 && delay[1] == 16) || (delay[0] == 16 && delay[1] == 10)),
	   "the keys again in 10 ms, the sticks in 16");
	CK(g_abs_seen[ABS_X] && g_absv[ABS_X] == 0 && g_absv[ABS_Y] == 0 && g_absv[ABS_RX] == 0 && g_absv[ABS_RY] == 0,
	   "at rest: the middle");

	/* TrimUI's defaults: 2750 (702 over the middle) and 1450 (598 under)
	 * are full scale, the reading's positive side reported negative */
	frame(2750, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -1800 && g_absv[ABS_Y] == 0, "left at 2750: full left (%d)", g_absv[ABS_X]);
	frame(1450, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == 1800, "left at 1450: full right (%d)", g_absv[ABS_X]);
	frame(2048, 2750, 2000, 2100);
	CK(g_absv[ABS_Y] == -1800 && g_absv[ABS_X] == 0, "up: Y at 2750, full up (%d)", g_absv[ABS_Y]);
	frame(2048 + 351, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -(351 * 257 / 100), "half way: %d", g_absv[ABS_X]);
	/* The dead middle, round, 180 of 1800 after the gains */
	frame(2048 + 40, 2048 - 35, 2000, 2100);
	CK(g_absv[ABS_X] == 0 && g_absv[ABS_Y] == 0, "inside the dead middle (102, -105: 146 out): still (%d %d)",
	   g_absv[ABS_X], g_absv[ABS_Y]);
	frame(2048 + 80, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -(80 * 257 / 100), "past it: as it is, no step taken out (%d)", g_absv[ABS_X]);
	frame(2048 + 60, 2048 + 60, 2000, 2100);
	CK(g_absv[ABS_X] == -154 && g_absv[ABS_Y] == -154,
	   "round, not square: 154 each way is 218 out, past it (%d %d)", g_absv[ABS_X], g_absv[ABS_Y]);
	/* The right stick from its own middle */
	frame(2048, 2048, 2000 + 100, 2100 - 100);
	CK(g_absv[ABS_RX] == -257 && g_absv[ABS_RY] == 302, "the right stick from its own middle (%d %d)",
	   g_absv[ABS_RX], g_absv[ABS_RY]);
	/* More than 12 bits: clamped, as the daemon clamps */
	frame(0xffff, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -1800, "a reading over 4095 is 4095: full scale (%d)", g_absv[ABS_X]);

	/* The gains in sysfs, named by the reported direction: an inverted
	 * axis's negative is the reading's positive side */
	CK(show("abs_x_neg_tuning") == 257 && show("abs_x_pos_tuning") == 302 && show("abs_ry_neg_tuning") == 257 &&
	   show("abs_ry_pos_tuning") == 302, "the tree's gains, by the reported direction");
	CK(store("abs_x_neg_tuning", "100\n") > 0 && show("abs_x_neg_tuning") == 100, "a gain written");
	frame(2750, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == -702, "...taken at the next poll (%d)", g_absv[ABS_X]);
	frame(1450, 2048, 2000, 2100);
	CK(g_absv[ABS_X] == 1800, "the other way's own (%d)", g_absv[ABS_X]);
	CK(store("abs_x_neg_tuning", "0") == -EINVAL && store("abs_x_neg_tuning", "1001") == -EINVAL &&
	   store("abs_x_neg_tuning", "x") == -EINVAL && show("abs_x_neg_tuning") == 100, "1 to 1000 only");
	{
		static const char *const names[8] = { "abs_x_neg_tuning", "abs_x_pos_tuning", "abs_y_neg_tuning",
		                                       "abs_y_pos_tuning", "abs_rx_neg_tuning", "abs_rx_pos_tuning",
		                                       "abs_ry_neg_tuning", "abs_ry_pos_tuning" };

		for (i = 0; i < 8; i++) CK(store(names[i], "100") > 0, "%s written", names[i]);
	}
	frame(2750, 1450, 2000 - 300, 2100 + 300);
	CK(g_absv[ABS_X] == -702 && g_absv[ABS_Y] == 598 && g_absv[ABS_RX] == 300 && g_absv[ABS_RY] == -300,
	   "at 100 everywhere, the calibration's measure: the distance from the middle, inverted (%d %d %d %d)",
	   g_absv[ABS_X], g_absv[ABS_Y], g_absv[ABS_RX], g_absv[ABS_RY]);

	/* A converter that does not answer: that stick not reported, said,
	 * the other and the keys go on */
	g_conv[1].fail = true;
	g_log[0] = '\0';
	frame(2048 + 400, 2048, 2000, 2100);
	CK(g_abs_seen[ABS_X] && !g_abs_seen[ABS_RX] && !g_abs_seen[ABS_RY] && strstr(g_log, "0x28") != NULL,
	   "the right converter failing: the left reported, the right not, and said (%s)", g_log);
	g_conv[1].fail = false;

	/* Sleep: no poll left to read a pin or the bus; both again after */
	CK(kstub_driver->driver.pm->suspend(&g_pdev.dev) == 0 && pending(NULL, NULL) == 0, "suspend: no poll left");
	CK(kstub_driver->driver.pm->resume(&g_pdev.dev) == 0 && pending(delay, freezable) == 2 && delay[0] == 0 &&
	   delay[1] == 0 && freezable[0] && freezable[1], "resume: both polls again, now");
	CK(kstub_driver->remove(&g_pdev) == 0 && pending(NULL, NULL) == 0 && !g_group, "removed: no poll, no files");
	if (g_action) g_action(g_action_data);
	CK(g_bus_put, "the bus given back");
	CK(!g_bad_msgs, "every transfer the register, then four bytes");
}

static void refusals(void)
{
	printf("a node it cannot read:\n");
	reset(&NODE_BRICKPRO);
	g_bus_there = false;
	CK(kstub_driver->probe(&g_pdev) == -EPROBE_DEFER && !g_registered, "the sticks' bus not there yet: later");
	reset(&NODE_MISMATCH);
	CK(kstub_driver->probe(&g_pdev) == -EINVAL && !g_registered, "a code fewer than pins: refused");
	reset(&NODE_NOADDRS);
	CK(kstub_driver->probe(&g_pdev) == -EINVAL && !g_registered, "a sticks bus without addresses: refused");
}

int main(void)
{
	the_brick();
	the_brick_pro();
	refusals();
	if (fails) {
		printf("brick-pad: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("brick-pad: %d checks passed\n", checks);
	return 0;
}
