#!/bin/sh
# The R36S's plastron board holds the hardware facts its own firmware proves
# (docs/devices/r36s.md, "The hardware"), which nothing on this Mac can try
# on the unit. Each line below is read from the files as they are: ZyperOS's
# device tree (rk3326-gameconsole-r36s-zyperos.dts, ROCKNIX's beside it), its
# overlay and its launcher file.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board/r36s
Z=$B/dts/rk3326-gameconsole-r36s-zyperos.dts
R=$B/dts/rk3326-gameconsole-r3xs.dtsi
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# Lines that are not comments: no // lines, no /* */ blocks
code() { sed -e 's#//.*##' "$1" | awk '/\/\*/ { c = 1 } !c { print } /\*\// { c = 0 }'; }

# A node's body in ZyperOS's tree: the lines from "NAME {" to its "};"
node() { code "$Z" | awk -v n="$1" 'index($0, n " {") == 1 { on = 1; next } on && /^};/ { exit } on'; }

# 1. The headphone jack: gpio2 PC6, active low, as the stock tree the R36S's
# card boots (rk3326-rg351mp-linux.dtb) and every genuine board's tree in
# dArkOSen-R36S have it; ROCKNIX's active high read "plugged" with nothing in
# the jack on board R36S-V12
node '&{/rk817-sound}' | grep -q 'simple-audio-card,hp-det-gpios = <&gpio2 RK_PC6 GPIO_ACTIVE_LOW>;' &&
	ok "the jack line: gpio2 PC6, active low, as the stock tree" ||
	bad "ZyperOS's tree does not set the jack line to <&gpio2 RK_PC6 GPIO_ACTIVE_LOW> on /rk817-sound"
code "$R" | grep -q '^	rk817-sound {' &&
	ok "ROCKNIX's tree has the sound card at /rk817-sound, which ZyperOS's tree names" ||
	bad "ROCKNIX's tree has no /rk817-sound for ZyperOS's tree to change"
code "$Z" | grep 'RK_PC6' | grep -q 'GPIO_ACTIVE_HIGH' &&
	bad "ZyperOS's tree reads gpio2 PC6 active high"

# 2. The launcher reads no jack (src/device/pixel2.c's RK_JACK, 1 unless a
# device says 0): the line reads high with headphones in and with none, and
# its interrupt never counts (R36S-V21, test.8 and test.9; V12 the same), so
# its switch would only say "no headphones" with headphones in
grep -q '^#define RK_JACK[[:space:]]*0' src/device/r36s.c &&
	ok "the launcher reads no jack on the R36S (RK_JACK 0): the line never moves" ||
	bad "src/device/r36s.c reads the jack (no RK_JACK 0), whose line never moves"

# 2a. Every change of that switch is in the launcher's log, the first reading
# too: test.8 showed no headphones mark with headphones in, and nothing in
# its log said whether the kernel's switch ever moved (pixel2.c's
# plat_audio_jack_poll, which the input poll runs, reads it for the volume's
# window; the mark reads the same switch, plat_headphones_present)
P=src/device/pixel2.c
jp=$(awk '/^void plat_audio_jack_poll\(void\)/ { on = 1 } on { print } on && /^}/ { exit }' "$P")
echo "$jp" | grep -q 'audio: headphone jack %s' && echo "$jp" | grep -q 'hp != said' &&
	ok "the launcher logs each change of the jack's switch (plat_audio_jack_poll)" ||
	bad "pixel2.c's plat_audio_jack_poll does not log the jack's switch when it changes"
grep -q '^bool plat_headphones_present(void) { return jack_present() != 0; }' "$P" &&
	grep -q 'm->phones = plat_headphones_present();' src/main.c &&
	ok "the status bar's headphones read the same switch (plat_headphones_present)" ||
	bad "the headphones mark does not read pixel2.c's jack_present through plat_headphones_present"

# 2c. And the line under the switch, from the card's start for ten minutes
# (sd/r36s/device.sh's device_jack_follow): the jack GPIO's level and flags
# from debugfs, its pin's pull, and simple-card's interrupt count, each time
# one changes, so a plug in and out shows which way the line reads and
# whether its interrupt comes
D=sd/r36s/device.sh
grep -q '^	device_jack_follow >> "\$LOG" 2>&1 &$' "$D" &&
	grep -q "grep -h -i -E 'headphone|hp-det' /sys/kernel/debug/gpio" "$D" &&
	grep -q "grep 'Headphone detection' /proc/interrupts" "$D" &&
	grep -q "(gpio2-22)" "$D" &&
	ok "the card's log follows the jack's line: level, pull and interrupts (device_jack_follow)" ||
	bad "sd/r36s/device.sh does not log the jack line's GPIO, pull and interrupt count"

# 2b. And Diatom in a game, the same way (its port/pixel2.c's RK_JACK, 1
# unless a port says 0, on the codec's SW_HEADPHONE_INSERT): a game keeps the
# speaker's volume window, as the home does
grep -q '^#define RK_JACK[[:space:]]*0' diatom/port/r36s.c &&
	ok "Diatom's R36S port reads no jack either (RK_JACK 0)" ||
	bad "diatom/port/r36s.c reads the jack (no RK_JACK 0) while the launcher does not"
awk '/^#ifndef RK_JACK/ { getline; print; exit }' diatom/port/pixel2.c | grep -q '^#define RK_JACK[[:space:]]*1' &&
	grep -q 'RK_JACK && g_jack_fd < 0 && BIT_IS_SET(sw, SW_HEADPHONE_INSERT)' diatom/port/pixel2.c &&
	ok "Diatom's RK3326 port reads SW_HEADPHONE_INSERT unless a port says RK_JACK 0" ||
	bad "diatom/port/pixel2.c does not default RK_JACK to 1 or does not read SW_HEADPHONE_INSERT by it"

# 3. The output held at HP, where the speaker and the headphones both play,
# as the stock firmware holds SPK_HP: the jack does not move it
grep -qx 'OUTPUT=HP' $B/rootfs-overlay/etc/default/jackswitch &&
	ok "jackswitch holds the output at HP" ||
	bad "board/r36s's etc/default/jackswitch does not hold OUTPUT=HP"

if [ "$fails" -gt 0 ]; then
	echo "r36s-board-check: $fails failed"
	exit 1
fi
echo "r36s-board-check: all passed"
