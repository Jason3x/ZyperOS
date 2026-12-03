#!/bin/sh
# A GKD Pixel 2 fed by another ZyperOS handheld's port (the Link Cable,
# T-82, 2026-12-03): its PHY sees a computer's port there (BC1.2: SDP) and its
# RK817 took 1.5 A, which the other one's boost drew from its battery on top
# of its own game, and the host restarted on its RK817's undervoltage reset
# (ON_SOURCE 0x14). A computer's port keeps its 1.5 A; the two ends tell each
# other apart by the gadget's second configuration. usbrole's own rule is
# replayed by check-usbrole (ur_fed_*); here, what the other pieces must say
# for that rule to hold, read from the files as they are, and the kernel's
# pick of the input limit taken out of its patch and run:
#  1. board/px2's S40usbgadget offers configuration 2, "Fed by a handheld",
#     with the same NCM function at 450 mA, after configuration 1, which a
#     computer takes, and Windows' OS descriptors stay on configuration 1;
#     usbrole's UR_FED_CONFIG is that number, and the Pixel 2's cap
#     (FED_INPUT_UA) is that configuration's MaxPower;
#  2. the kernel says which configuration the host set (the gadget's
#     "configuration", set before the state usbrole is woken by), where
#     usbrole reads it, and usbrole picks it on the other end only once the
#     kernel's own choice is made (the generic driver's bind);
#  3. the RK817's input_current_limit can be written, a cap for the cable
#     that is in, let go at its plug-in and plug-out, and its pick of the
#     table's step (rk817_ilim_pick), replayed for each port and cap;
#  4. the launcher brings usb0 up for a gadget usbrole bound.
# No Docker, no kernel, no device.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
G=$B/board/px2/rootfs-overlay/etc/init.d/S40usbgadget
D=$B/board/px2/rootfs-overlay/etc/default/usbrole
K=$B/board/px2/patches/linux
COMPOSITE=$K/9-px2-usbfed-1-gadget-configuration.patch
CAP=$K/9-px2-usbfed-2-rk817-input-cap.patch
R=$B/package/usbrole/src
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# Lines that are not comments
sh_code() { sed -e 's/^[[:space:]]*#.*//' "$1"; }

# 1. The gadget's two configurations
[ -r "$G" ] || { bad "no $G"; echo "usbfed-check: $fails failed"; exit 1; }
FED_N=$(sh_code "$G" | sed -n 's#.*"Fed by a handheld" > configs/c\.\([0-9][0-9]*\)/strings/0x409/configuration.*#\1#p')
[ -n "$FED_N" ] && ok "S40usbgadget offers \"Fed by a handheld\" as configuration $FED_N" ||
	bad "S40usbgadget has no configuration named \"Fed by a handheld\""
FED_N=${FED_N:-2}
sh_code "$G" | grep -q "ln -s \"\$GADGET/functions/ncm.usb0\" configs/c.$FED_N/" &&
	ok "configuration $FED_N has the NCM function (usb0, the Link Cable's network)" ||
	bad "configuration $FED_N does not link functions/ncm.usb0"
MAXP=$(sh_code "$G" | sed -n "s#.*echo \([0-9][0-9]*\) > configs/c\.$FED_N/MaxPower.*#\1#p")
[ -n "$MAXP" ] && [ "$MAXP" -le 500 ] &&
	ok "configuration $FED_N asks $MAXP mA, within a USB 2 port's 500 (the host's root port budget)" ||
	bad "configuration $FED_N's MaxPower is not set, or over 500 mA: '$MAXP'"
C1=$(sh_code "$G" | grep -n 'mkdir -p configs/c.1/' | head -n1 | cut -d: -f1)
CN=$(sh_code "$G" | grep -n "mkdir -p configs/c.$FED_N/" | head -n1 | cut -d: -f1)
[ -n "$C1" ] && [ -n "$CN" ] && [ "$C1" -lt "$CN" ] && [ "$FED_N" != 1 ] &&
	ok "configuration 1 is made first, so a computer takes it (index 0)" ||
	bad "configuration 1 is not made before configuration $FED_N"
sh_code "$G" | grep -q 'os_desc/c\.1\|"$GADGET/configs/c.1" os_desc/' &&
	! sh_code "$G" | grep -q "configs/c.$FED_N\" os_desc/" &&
	ok "Windows' OS descriptors stay on configuration 1" ||
	bad "os_desc does not link configuration 1 alone"
RN=$(sed -n 's/^#define UR_FED_CONFIG[[:space:]]*\([0-9][0-9]*\).*/\1/p' $R/rule.h)
[ "$RN" = "$FED_N" ] && ok "usbrole's UR_FED_CONFIG is configuration $FED_N" ||
	bad "usbrole's UR_FED_CONFIG '$RN' is not S40usbgadget's configuration $FED_N"
UA=$(sed -n 's/^FED_INPUT_UA=\([0-9][0-9]*\)$/\1/p' "$D" 2>/dev/null)
[ -n "$UA" ] && [ -n "$MAXP" ] && [ "$UA" = "$((MAXP * 1000))" ] &&
	ok "the Pixel 2's cap, FED_INPUT_UA $UA, is what configuration $FED_N asks" ||
	bad "the Pixel 2's FED_INPUT_UA '$UA' is not configuration $FED_N's MaxPower '$MAXP' mA"

# 2. The configuration the host set, in the kernel and in usbrole
[ -r "$COMPOSITE" ] && ok "the kernel has $(basename "$COMPOSITE")" || bad "no $COMPOSITE"
awk '/^[-+ ]/ && /cdev->config = c;/ && !/^-/ { c = NR } /^\+.*usb_gadget_set_state\(gadget, USB_STATE_CONFIGURED\);/ { s = NR }
     END { exit !(c && s && c < s) }' "$COMPOSITE" 2>/dev/null &&
	grep -q '^-	usb_gadget_set_state(gadget, USB_STATE_CONFIGURED);' "$COMPOSITE" &&
	ok "set_config sets cdev->config before the state that wakes usbrole" ||
	bad "the composite patch does not move usb_gadget_set_state after cdev->config = c"
grep -q '^+static DEVICE_ATTR_RO(configuration);' "$COMPOSITE" 2>/dev/null &&
	grep -q '^+	ret = device_create_file(&gadget->dev, &dev_attr_configuration);' "$COMPOSITE" &&
	grep -q '^+	device_remove_file(&cdev->gadget->dev, &dev_attr_configuration);' "$COMPOSITE" &&
	grep -q '^+	value = cdev->config ? cdev->config->bConfigurationValue : 0;' "$COMPOSITE" &&
	ok "the gadget's \"configuration\" is made, removed and reads bConfigurationValue" ||
	bad "the composite patch does not make the gadget's \"configuration\" attribute"
grep -q '"%s/%s/configuration", dir, e->d_name' $R/usbrole.c &&
	grep -q '"/sys/class/udc/%s/device", udc' $R/usbrole.c &&
	ok "usbrole reads the gadget's \"configuration\" beside its controller" ||
	bad "usbrole does not read /sys/class/udc/<udc>/device/gadget*/configuration"
grep -q '"/sys/class/udc/%s/state"' $R/usbrole.c && grep -q 'POLLPRI' $R/usbrole.c &&
	ok "usbrole is woken by the controller's state (POLLPRI), no timer" ||
	bad "usbrole does not poll the UDC's state for POLLPRI"
awk '/!strncmp\(msg, "bind@", 5\)/ { b = 1 } b && /DRIVER=usb"/ { d = 1 } b && /fed_pick\(last \+ 1\)/ { p = 1 }
     END { exit !(b && d && p) }' $R/usbrole.c &&
	! awk '/!strncmp\(msg, "add@", 4\)\) \{/ { a = 1 } a && /^\t\t\}/ { a = 0 } a && /fed_pick/ { f = 1 } END { exit !f }' $R/usbrole.c &&
	ok "the feeding end picks on the generic driver's bind, after the kernel's own choice" ||
	bad "usbrole does not pick the configuration on bind@ with DRIVER=usb (at add@ the kernel sets it back)"

# 3. The RK817's input limit for a cable
[ -r "$CAP" ] && ok "the kernel has $(basename "$CAP")" || bad "no $CAP"
grep -q '^+	.set_property = rk817_chg_set_prop,' "$CAP" 2>/dev/null &&
	grep -q '^+	.property_is_writeable = rk817_chg_prop_writeable,' "$CAP" &&
	ok "the charger's input_current_limit can be written" ||
	bad "rk817_chg_desc has no set_property and property_is_writeable"
[ "$(grep -c '^+	charger->input_cap_ma = 0;' "$CAP" 2>/dev/null)" = 2 ] &&
	ok "a cable's cap is let go at its plug-in and its plug-out" ||
	bad "input_cap_ma is not let go at both plug-in and plug-out"
awk '/^\+static int rk817_chg_set_prop\(/ { on = 1 } on && /return -ENODEV;/ { n = 1 } on && /^\+}/ { exit } END { exit !n }' "$CAP" 2>/dev/null &&
	ok "a write with no cable in is refused (-ENODEV), so a cap never outlives its cable" ||
	bad "rk817_chg_set_prop takes a cap with no cable in"
grep -q '^#define INPUT_LIMIT SUPPLY "/input_current_limit"' $R/usbrole.c &&
	grep -q '^#define SUPPLY[[:space:]]*"/sys/class/power_supply/rk817-charger"$' $R/usbrole.c &&
	ok "usbrole writes the cap to rk817-charger's input_current_limit" ||
	bad "usbrole does not write /sys/class/power_supply/rk817-charger/input_current_limit"
# Buildroot applies a folder's patches in LC_ALL=C order of their names: the
# cap rewrites rk817_set_input_limit as the DCP and charge limit patches left it
ORDER="2-rk3326-038-rk817-charger-dcp-input-limit.patch 9-px2-rk817-charge-limit.patch 9-px2-rk817-wear3-charger-start.patch $(basename "$CAP")"
[ "$(printf '%s\n' $ORDER | LC_ALL=C sort | tr '\n' ' ')" = "$ORDER " ] &&
	[ "$(ls $K | LC_ALL=C sort | tail -n1)" = "$(basename "$CAP")" ] &&
	ok "the cap's patch applies last, after the rk817 patches it builds on" ||
	bad "the cap's patch does not sort after: $ORDER"

# rk817_ilim_pick as the patch has it, with the table and the steps' names
# out of the patches before it
T=build-native/usbfed-check
mkdir -p $T
{
	echo '#include <stdbool.h>'
	echo '#include <stdio.h>'
	echo '#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))'
	sed -n 's/^+\(static const int rk817_ilim_ma\[\] = .*\)/\1/p' $K/2-rk3326-038-rk817-charger-dcp-input-limit.patch
	sed -n 's/^+\(#define RK817_ILIM_80MA[[:space:]]\)/\1/p' $K/9-px2-rk817-charge-limit.patch
	sed -n 's/^+\(#define RK817_ILIM_1500MA[[:space:]]\)/\1/p;s/^+\(#define RK817_ILIM_2000MA[[:space:]]\)/\1/p' \
		$K/2-rk3326-038-rk817-charger-dcp-input-limit.patch
	sed -n '/^+static int rk817_ilim_pick(/,/^+}/s/^+//p' "$CAP" 2>/dev/null
	cat <<'EOF'
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
int main(void)
{
	/* The port's own: 1.5 A from a computer's port (or another
	 * handheld's), 2 A from a charger, 80 mA held at the charge limit */
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 0, false)] == 1500, "a computer's port, no cap: not 1.5 A");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(true, 0, false)] == 2000, "a charger, no cap: not 2 A");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 0, true)] == 80, "held at the limit: not 80 mA");
	/* Fed by a handheld: usbrole's 450000 uA */
	CHECK(rk817_ilim_pick(false, 450, false) == 0, "a handheld's port capped at 450 mA: not the table's 450 (sel 0)");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 450, true)] == 80, "the charge limit's hold lost to a cap");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 1000, false)] == 850, "a cap of 1000 mA: not 850");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 80, false)] == 80, "a cap of 80 mA: not 80");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(false, 3000, false)] == 1500, "a cap over a computer's port's own raised it");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(true, 1750, false)] == 1750, "a charger capped at 1750 mA: not 1750");
	CHECK(rk817_ilim_ma[rk817_ilim_pick(true, 3000, false)] == 2000, "a cap over a charger's own raised it");
	/* Every cap the kernel takes (80 mA up): the largest step not over
	 * it and not over the port's own */
	for (int dcp = 0; dcp < 2; dcp++)
		for (int cap = 80; cap <= 4000; cap++) {
			int own = dcp ? 2000 : 1500, want = 0, got = rk817_ilim_ma[rk817_ilim_pick(dcp, cap, false)];

			for (unsigned i = 0; i < ARRAY_SIZE(rk817_ilim_ma); i++)
				if (rk817_ilim_ma[i] <= cap && rk817_ilim_ma[i] <= own && rk817_ilim_ma[i] > want)
					want = rk817_ilim_ma[i];
			if (got != want) {
				CHECK(0, "%s capped at %d mA: %d mA, not %d", dcp ? "a charger" : "a computer's port", cap, got, want);
				break;
			}
		}
	if (!fails)
		printf("  ok   rk817_ilim_pick: 1.5 A from a computer's port, 2 A from a charger, 450 mA fed by a handheld, "
		       "the largest step under any cap, never over the port's own, and the hold above all\n");
	return fails != 0;
}
EOF
} > $T/pick.c
if cc -std=c11 -Wall -Wextra -Werror -O1 -o $T/pick $T/pick.c 2>$T/cc.log; then
	$T/pick || fails=$((fails + 1))
else
	bad "rk817_ilim_pick out of $(basename "$CAP") did not build ($T/cc.log)"
fi

# 4. The launcher: a gadget usbrole bound has no bind of the launcher's to
# finish (after_bind), so usb0 comes up when the Link Cable or File Transfer
# asks for it and finds it bound
P=src/device/pixel2.c
awk 'index($0, "bool plat_usb_link(int op)") == 1 { on = 1 } on && /^}/ { exit } on' $P |
	grep -q 'if (op == 1 && on && gadget_idle() && netdev_missing()) net_ask(NET_UP);' &&
	ok "plat_usb_link brings usb0 up for a gadget found bound" ||
	bad "pixel2.c's plat_usb_link does not bring usb0 up for a gadget usbrole bound"

if [ "$fails" -gt 0 ]; then
	echo "usbfed-check: $fails failed"
	exit 1
fi
echo "usbfed-check: all passed"
