#!/bin/sh
# Wi-Fi's start and stop scripts, plastron's /etc/init.d/wpa_supplicant: the
# Pixel 2's and the R36S's (board/px2), and the Brick's and the Smart Pro's
# (board/brick), each against stand-ins for wpa_supplicant, wpa_cli,
# ifconfig, wifi-dhcp, the Pixel 2's watcher and the Brick's insmod and
# rmmod. start brings up one supplicant with the DHCP client's owner (and on
# the Pixel 2 its watcher), and none while one answers; stop ends it and
# takes its PID file away (and on the Brick then takes the chip's module
# out); nothing a start leaves running keeps the script's lock, so a stop
# right after it returns; two starts at once start one supplicant, both
# succeed, its PID file names it, and a stop after them ends it. On the
# Brick, a stop while radio (the hotspot's chip on, no supplicant) is still
# loading the chip's modules waits for it, and takes them out after.
#
# And the XR829's own address, which it has none of: the driver gets the
# unit's (macaddr=, the boot helper's WLAN_MAC, ZyperOS's src/cableid.h,
# built here from the tree) from its serial in the device tree, the same at
# every load, another for another unit, the Smart Pro's from its own card
# folder; never from /sys/class/sunxi_info, whose serial was every word
# 0xffffffff on every unit (the TF-A BL31 there has no Allwinner monitor
# call), so every Brick and Smart Pro had a6:60:ff:cd:8f:7a and two of them
# could not link. A helper that fails leaves the driver its own address,
# and says so.
#
# The stand-in supplicant does what wpa_supplicant 2.11 does when another one
# already has its control socket: it gives up, and its deinit removes the -P
# file whatever happened (wpa_supplicant_deinit: os_daemonize_terminate), the
# running one's. flock is the computer's (Linux), or where there is none
# (macOS) one in perl that takes the same lock on the descriptor it is
# given. Runs with the computer's sh; the devices' is busybox 1.37's ash.
set -u
ROOT=$(pwd)
TOP=$(mktemp -d "${TMPDIR:-/tmp}/wifi-start-check.XXXXXX")
PATH0=$PATH
fails=0
# The computer's own flock, looked for once: a stand-in made for one script
# is not the next one's
have_flock=$(command -v flock)
# The boot helper, as the image carries it (/usr/lib/zyperos/cableid), and
# two units' serials in the form U-Boot's serial# has on the TrimUI
# handhelds (the SID's first word and a CRC-32 of the other three)
CABLEID=$TOP/cableid
SERIAL1=5a17e2c04d9b3f61
SERIAL2=1f6a00c3e2d4b809

cleanup() {
	for p in $(cat "$TOP"/*/procs 2> /dev/null); do
		kill -9 "$p" 2> /dev/null
	done
	rm -rf "$TOP"
}
trap cleanup EXIT

ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# A fresh place and stand-ins for the script NAME at PATH
setup() {
	T=$TOP/$1
	SCRIPT=$2
	mkdir -p "$T/bin" "$T/run" "$T/net/wlan0" "$T/data"
	: > "$T/procs"
	: > "$T/tries"
	: > "$T/dhcp.log"
	: > "$T/actions"

	# wpa_supplicant -B -P FILE: the interface set up first (a moment, as
	# nl80211's is), then its control socket. One there already is another
	# supplicant's: this one gives up, and as it ends (another moment) its
	# deinit removes the -P file. Running, it keeps what it was given but
	# its standard ones, as daemon(0, 0) does
	cat > "$T/bin/wpa_supplicant" << EOF
#!/bin/sh
pidf=
while [ \$# -gt 0 ]; do
	[ "\$1" = -P ] && { pidf=\$2; shift; }
	shift
done
echo try >> "$T/tries"
sleep 0.3
if ! mkdir "$T/sock" 2> /dev/null; then
	sleep 0.2
	rm -f "\$pidf"
	exit 255
fi
"$T/bin/supplicant-run" < /dev/null > /dev/null 2>&1 &
echo \$! >> "$T/procs"
echo \$! > "\$pidf"
EOF
	# The supplicant running: on TERM its control socket goes, and it ends
	cat > "$T/bin/supplicant-run" << EOF
#!/bin/sh
trap 'rmdir "$T/sock"; exit 0' TERM
while :; do
	sleep 1 &
	wait \$!
done
EOF
	# wpa_cli ping: PONG while a supplicant has its control socket
	cat > "$T/bin/wpa_cli" << EOF
#!/bin/sh
case " \$* " in
*" ping "*)
	[ -d "$T/sock" ] && { echo PONG; exit 0; }
	echo "Failed to connect to non-global ctrl_ifname: wlan0  error: No such file or directory"
	exit 255
	;;
esac
EOF
	cat > "$T/bin/ifconfig" << EOF
#!/bin/sh
echo "ifconfig \$*" >> "$T/actions"
EOF
	# The Brick's chip: each module a moment to load (the last uploads the
	# chip's firmware)
	cat > "$T/bin/insmod" << EOF
#!/bin/sh
sleep 0.1
echo "insmod \${1##*/}\${2:+ \$2}" >> "$T/actions"
EOF
	cat > "$T/bin/rmmod" << EOF
#!/bin/sh
echo "rmmod \$*" >> "$T/actions"
EOF
	# The Pixel 2's watcher: it stays, with what it was given
	cat > "$T/bin/watch" << EOF
#!/bin/sh
echo \$\$ >> "$T/procs"
exec sleep 60
EOF
	# wifi-dhcp: start leaves wpa_cli in action mode running (-B), with
	# what it was given but its standard ones; stop ends it
	cat > "$T/bin/dhcp" << EOF
#!/bin/sh
echo "\$*" >> "$T/dhcp.log"
case \$2 in
start)
	sleep 60 < /dev/null > /dev/null 2>&1 &
	echo \$! >> "$T/procs"
	echo \$! > "$T/run/cli.pid"
	;;
stop)
	p=\$(cat "$T/run/cli.pid" 2> /dev/null)
	[ -n "\$p" ] && kill "\$p" 2> /dev/null
	rm -f "$T/run/cli.pid"
	;;
esac
exit 0
EOF
	if [ -z "$have_flock" ]; then
		cat > "$T/bin/flock" << 'EOF'
#!/bin/sh
exec perl -MFcntl=:flock -e 'open(my $f, ">&=", $ARGV[0]) or die "flock: $!\n"; flock($f, LOCK_EX) or die "flock: $!\n"' "$1"
EOF
	fi
	chmod +x "$T/bin/"*
	PATH="$T/bin:$PATH0"
	USERDATA_PATH=$T/data
	WIFI_RUN=$T/run
	WIFI_NET=$T/net
	WIFI_WATCH=$T/bin/watch
	WIFI_DHCP=$T/bin/dhcp
	# The unit: its system file, its card, and the serial U-Boot put in its
	# device tree, which the boot helper reads (CABLEID_DT)
	WIFI_CABLEID=$CABLEID
	WIFI_SYSTEM=$T/system
	WIFI_CARD=$T/card
	CABLEID_DT=$T/serial-number
	echo "device brick" > "$T/system"
	echo "$SERIAL1" > "$T/serial-number"
	export PATH USERDATA_PATH WIFI_RUN WIFI_NET WIFI_WATCH WIFI_DHCP WIFI_CABLEID WIFI_SYSTEM WIFI_CARD CABLEID_DT
	PIDF=$T/run/wpa_supplicant.pid
}

svc() { sh "$SCRIPT" "$@" > /dev/null 2>&1; }
tries() { grep -c . "$T/tries"; }
did() { grep -qx "$1" "$T/actions"; }
# The line of the last action $1, 0 for none
at() { grep -nx "$1" "$T/actions" | tail -n 1 | cut -d: -f1 | grep . || echo 0; }
# The supplicant the PID file names, running
named() {
	p=$(cat "$PIDF" 2> /dev/null)
	[ -n "$p" ] && kill -0 "$p" 2> /dev/null
}
# No supplicant left: its socket gone, at most 2 s after a stop
gone() {
	i=0
	while [ -d "$T/sock" ] && [ $i -lt 20 ]; do
		sleep 0.1
		i=$((i + 1))
	done
	[ ! -d "$T/sock" ]
}
# The jobs given, ended within 10 s or killed then: a start or a stop that
# waits for a lock nobody lets go of. Their statuses in st1 st2, 143 for a
# killed one. The guard's sleep keeps no output of this script's open
finish() {
	( exec > /dev/null 2>&1; sleep 10; kill "$@" ) &
	guard=$!
	st1=0 st2=0
	wait "$1" || st1=$?
	[ $# -gt 1 ] && { wait "$2" || st2=$?; }
	kill "$guard" 2> /dev/null
	wait "$guard" 2> /dev/null
}

# What every script does; $1 is px2 or brick
common() {
	svc start &
	finish $!
	named && [ $st1 -eq 0 ] && [ "$(tries)" -eq 1 ] &&
		ok "start: one supplicant, its PID file names it" ||
		bad "start: status $st1, $(tries) supplicant(s) started, PID file '$(cat "$PIDF" 2> /dev/null)'"
	if [ "$1" = brick ]; then
		did "insmod xr829_wlan.ko" && did "ifconfig wlan0 up" && grep -qx "wlan0 start" "$T/dhcp.log" &&
			ok "start: the chip's modules in, wlan0 up, the DHCP client's owner beside it" ||
			bad "start: '$(tr '\n' ',' < "$T/actions")', wifi-dhcp '$(cat "$T/dhcp.log")'"
	else
		did "ifconfig wlan0 up" && grep -qx "wlan0 start" "$T/dhcp.log" &&
			[ -s "$T/run/wifi-watch.pid" ] &&
			ok "start: wlan0 up, the DHCP client's owner and the watcher beside it" ||
			bad "start: '$(tr '\n' ',' < "$T/actions")', wifi-dhcp '$(cat "$T/dhcp.log")'"
	fi

	svc start &
	finish $!
	[ $st1 -eq 0 ] && [ "$(tries)" -eq 1 ] && named &&
		ok "a start with one answering: no second" ||
		bad "a start with one answering: status $st1, $(tries) supplicant(s) started"

	: > "$T/actions"
	svc stop &
	finish $!
	if [ $st1 -eq 143 ]; then
		bad "stop still waiting 10 s in: something the start left running holds the lock"
	else
		ok "stop returns: nothing the start left running holds the lock"
	fi
	gone && [ ! -e "$PIDF" ] && grep -qx "wlan0 stop" "$T/dhcp.log" && did "ifconfig wlan0 down" &&
		ok "stop: the supplicant ended, its PID file gone, the DHCP client's owner ended, wlan0 down" ||
		bad "stop: supplicant $([ -d "$T/sock" ] && echo running || echo ended), PID file $([ -e "$PIDF" ] && echo kept || echo gone)"
	if [ "$1" = brick ]; then
		did "rmmod xr829_wlan" && ok "stop: the chip's module out (its power with it)" ||
			bad "stop: the chip's module left in"
	fi

	: > "$T/tries"
	svc start &
	a=$!
	svc start &
	b=$!
	finish $a $b
	[ "$(tries)" -eq 1 ] && ok "two starts at once: one supplicant" ||
		bad "two starts at once: $(tries) supplicants started"
	[ $st1 -eq 0 ] && [ $st2 -eq 0 ] && ok "two starts at once: both succeed" ||
		bad "two starts at once: statuses $st1 and $st2"
	named && ok "two starts at once: the PID file names the supplicant running" ||
		bad "two starts at once: the PID file is gone, or names none running"
	svc stop &
	finish $!
	gone && ok "a stop after two starts at once ends the supplicant" ||
		bad "a stop after two starts at once left the supplicant running: nothing can stop it"
}

${CC:-cc} -std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Werror -o "$CABLEID" tools/cableid.c src/cableid.c \
	2> "$TOP/cableid.log"

echo "wifi start and stop, the Pixel 2's and the R36S's (board/px2 init.d/wpa_supplicant):"
setup px2 "$ROOT/plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/wpa_supplicant"
common px2

echo "wifi start and stop, the Brick's and the Smart Pro's (board/brick init.d/wpa_supplicant):"
setup brick "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/wpa_supplicant"
common brick
# The hotspot's radio, then a stop as it is still loading the modules (the
# hotspot closed as it opened, or Wi-Fi turned off then): the stop waits,
# and the module comes out after it is in and wlan0 is up, never under it
: > "$T/actions"
svc radio &
a=$!
sleep 0.15
svc stop &
b=$!
finish $a $b
in=$(at "insmod xr829_wlan.ko")
up=$(at "ifconfig wlan0 up")
out=$(at "rmmod xr829_wlan")
[ $st1 -eq 0 ] && [ "$in" -gt 0 ] && [ "$up" -gt "$in" ] && [ "$out" -gt "$up" ] &&
	ok "a stop while radio loads the chip waits for it: the module out after it is in and wlan0 up" ||
	bad "a stop while radio loads the chip: radio $st1, '$(tr '\n' ',' < "$T/actions")'"

# The XR829's own address: the unit's, from the boot helper, given to the
# driver as it loads. ADDR1 and ADDR2 are what the helper says for the two
# serials; the helper's own scheme is check-cableid's
helper_mac() {
	CABLEID_DT=$1 "$CABLEID" "$2" "$T/card/.userdata/$2" | sed -n 's/^WLAN_MAC=//p'
}
# The macaddr= the last radio gave xr829_core, "none" for none
given() {
	l=$(grep '^insmod xr829_core.ko' "$T/actions" | tail -n 1)
	case "$l" in
	*" macaddr="*) echo "${l##* macaddr=}" ;;
	*) echo none ;;
	esac
}
# A radio after a stop, as a restart or the next hotspot: every module
# loaded again (the computer's /proc/modules has none of the XR829's)
fresh_radio() {
	: > "$T/actions"
	svc stop
	svc radio
}
if [ ! -x "$CABLEID" ]; then
	bad "the boot helper did not build: $(cat "$TOP/cableid.log")"
else
	echo "$SERIAL2" > "$T/serial-number2"
	ADDR1=$(helper_mac "$T/serial-number" brick)
	ADDR2=$(helper_mac "$T/serial-number2" brick)
	fresh_radio
	got1=$(given)
	[ -n "$ADDR1" ] && [ "$got1" = "$ADDR1" ] &&
		ok "radio gives the XR829 this unit's own address as its driver loads (macaddr=$got1)" ||
		bad "radio gave xr829_core macaddr '$got1', not the unit's '$ADDR1' (the boot helper's WLAN_MAC)"
	case "$got1" in
	[0-9a-f][26ae]:*) ok "the address is unicast and locally administered" ;;
	*) bad "the address '$got1' is not unicast and locally administered" ;;
	esac
	fresh_radio
	[ "$(given)" = "$got1" ] &&
		ok "the same unit, the same address at the next load (a restart, the hotspot)" ||
		bad "the next load gave '$(given)', not '$got1': the router sees a new device"
	echo "$SERIAL2" > "$T/serial-number"
	fresh_radio
	got2=$(given)
	[ -n "$ADDR2" ] && [ "$got2" = "$ADDR2" ] && [ "$got2" != "$got1" ] &&
		ok "another unit, another address ($got2): two of them can link" ||
		bad "another unit's serial gave '$got2' (its own is '$ADDR2', the first unit's '$got1')"
	[ "$got1" != a6:60:ff:cd:8f:7a ] && [ "$got2" != a6:60:ff:cd:8f:7a ] &&
		ok "neither is a6:60:ff:cd:8f:7a, the one every Brick and Smart Pro had" ||
		bad "a6:60:ff:cd:8f:7a again: every Brick and Smart Pro one address"
	# The Smart Pro runs this script too: its own card folder for the
	# helper, so a unit with no serial keeps its value where its cable
	# address's is
	echo "device smartpro" > "$T/system"
	echo "$SERIAL1" > "$T/serial-number"
	ADDRS=$(helper_mac "$T/serial-number" smartpro)
	fresh_radio
	[ "$(given)" = "$ADDRS" ] && [ "$ADDRS" = "$ADDR1" ] &&
		ok "the Smart Pro: its device's own card folder, and the address the serial's alone" ||
		bad "the Smart Pro gave '$(given)', the helper says '$ADDRS' (the Brick's for that serial '$ADDR1')"
	echo "device brick" > "$T/system"
	# The serial the kernel's sunxi_info printed on every unit is no source
	grep -v '^[[:space:]]*#' "$SCRIPT" | grep -q 'sunxi_info\|sunxi_serial' &&
		bad "the script reads /sys/class/sunxi_info: its serial was 0xffffffff in every word on every unit" ||
		ok "the script takes no address from /sys/class/sunxi_info (all-ones on every unit)"
	# A helper that cannot say: the driver's own address, a line on stderr,
	# and the chip still comes up
	: > "$T/actions"
	svc stop
	WIFI_CABLEID=$T/no-such-helper sh "$SCRIPT" radio > /dev/null 2> "$T/radio.err"
	st=$?
	[ $st -eq 0 ] && [ "$(given)" = none ] && did "insmod xr829_wlan.ko" && grep -q 'XR829' "$T/radio.err" &&
		ok "no helper: no macaddr=, it says so, and the chip comes up" ||
		bad "no helper: status $st, macaddr '$(given)', stderr '$(cat "$T/radio.err")'"
	svc stop
fi

if [ $fails -gt 0 ]; then
	echo "wifi start and stop: $fails check(s) failed"
	exit 1
fi
echo "wifi start and stop: every check passed"
