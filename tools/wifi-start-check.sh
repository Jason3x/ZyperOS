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
# And on the Brick, why the radio did not come up: a start or a radio whose
# chip module does not load (insmod's "Connection timed out", as a Smart
# Pro's did, 2026-12-08) says on standard error, which its callers put in
# the log, the XR829 driver's kernel lines from its last load only (none of
# an earlier load's, none of anything else's) and, with no wlan0, each of
# the chip's firmware files against the image's list: whole, damaged (both
# sums) or not on the card, and how to put them back. A start and a radio
# that worked never read the kernel's log or a file's bytes (boot time),
# and nor does a failure after the chip ran its firmware (wlan0 there).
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
# And its SHA-256, under the stand-in that counts each look: sha256sum, or
# macOS's shasum where there is none
if real_sha=$(command -v sha256sum); then :; else real_sha="shasum -a 256"; fi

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
	: > "$T/looks"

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
	# chip's firmware). INSMOD_FAIL names one that does not, as the Smart
	# Pro's driver said when its chip did not answer
	cat > "$T/bin/insmod" << EOF
#!/bin/sh
sleep 0.1
if [ "\${1##*/}" = "\${INSMOD_FAIL:-}.ko" ]; then
	echo "insmod: can't insert '\$1': Connection timed out" >&2
	exit 1
fi
echo "insmod \${1##*/}" >> "$T/actions"
EOF
	# The kernel's log, and the SHA-256: each look said in looks
	cat > "$T/bin/dmesg" << EOF
#!/bin/sh
echo dmesg >> "$T/looks"
cat "$T/dmesg.txt" 2> /dev/null
EOF
	cat > "$T/bin/sha256sum" << EOF
#!/bin/sh
echo sha256sum >> "$T/looks"
exec $real_sha "\$@"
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
	export PATH USERDATA_PATH WIFI_RUN WIFI_NET WIFI_WATCH WIFI_DHCP
	PIDF=$T/run/wpa_supplicant.pid
}

svc() { sh "$SCRIPT" "$@" > /dev/null 2>&1; }
# The script's standard error, which its callers put in the log, in said
svc_said() { sh "$SCRIPT" "$@" 2> "$T/said" > /dev/null; }
said() { grep -qxF -- "$1" "$T/said"; }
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

# Why the radio did not come up. The kernel's log: a load that worked, its
# driver out again, other drivers' lines, and the last load, whose chip
# never answered
cat > "$T/dmesg.txt" << 'EOF'
[    1.100000] sunxi-wlan soc@03000000:wlan@0: wlan_busnum (1)
[    9.000000] ======== XRADIO WIFI OPEN ========
[    9.100000] [XRADIO] Driver Label:XR_V02.16.83  Oct 31 2026 12:00:00
[    9.200000] sunxi-wlan soc@03000000:wlan@0: check wlan wlan_power voltage: 1800000
[    9.300000] mmc1: new high speed SDIO card at address 0001
[    9.400000] [XRADIO] Firmware Startup Done.
[   20.000000] usb 1-1: new high-speed USB device number 2 using ehci-platform
[   30.000000] ======== XRADIO WIFI CLOSE ========
[   40.000000] ======== XRADIO WIFI OPEN ========
[   40.100000] [XRADIO] Driver Label:XR_V02.16.83  Oct 31 2026 12:00:00
[   40.200000] sunxi-wlan soc@03000000:wlan@0: check wlan wlan_power voltage: 1800000
[   40.300000] axp2202-power: charger at 500 mA
[   42.300000] [SBUS] sdio probe timeout!
[   42.300100] [XRADIO] xradio_core_init failed (-110)!
EOF
# The chip's firmware: the image's list, with boot_xr829.bin and
# fw_xr829_bt.bin whole on the card, fw_xr829.bin damaged (one byte other,
# its size the same) and sdd_xr829.bin not there
mkdir -p "$T/closed"
: > "$T/xr829.list"
for f in boot_xr829.bin fw_xr829.bin sdd_xr829.bin fw_xr829_bt.bin; do
	printf 'the bytes of %s' "$f" > "$T/$f"
	sum=$($real_sha < "$T/$f" | cut -d ' ' -f 1)
	name=$(echo "$sum" | cut -c1-16)-$f
	echo "$(wc -c < "$T/$f" | tr -d ' ') $name $sum https://example.invalid/$f" >> "$T/xr829.list"
	case $f in
	fw_xr829.bin) fw_name=$name fw_sum=$sum; printf 'The bytes of %s' "$f" > "$T/closed/$name" ;;
	sdd_xr829.bin) sdd_name=$name ;;
	*) cp "$T/$f" "$T/closed/$name" ;;
	esac
done
fw_have=$($real_sha < "$T/closed/$fw_name" | cut -d ' ' -f 1)
fw_size=$(wc -c < "$T/closed/$fw_name" | tr -d ' ')
WIFI_CLOSED_LIST=$T/xr829.list
WIFI_CLOSED_DIR=$T/closed
export WIFI_CLOSED_LIST WIFI_CLOSED_DIR

svc stop
: > "$T/looks"
svc_said radio
st=$?
[ $st -eq 0 ] && [ ! -s "$T/looks" ] && ! grep -q '^wifi: ' "$T/said" &&
	ok "a radio that came up: no look at the kernel's log or a file's bytes, nothing said" ||
	bad "a radio that came up: status $st, looks '$(tr '\n' ',' < "$T/looks")', said '$(cat "$T/said")'"
svc stop
: > "$T/looks"
svc_said start
st=$?
[ $st -eq 0 ] && [ ! -s "$T/looks" ] && ! grep -q '^wifi: ' "$T/said" &&
	ok "a start that worked: no look at the kernel's log or a file's bytes, nothing said" ||
	bad "a start that worked: status $st, looks '$(tr '\n' ',' < "$T/looks")', said '$(cat "$T/said")'"
svc stop

# The chip's last module does not load, and the chip never made wlan0
rm -rf "$T/net/wlan0"
INSMOD_FAIL=xr829_wlan
export INSMOD_FAIL
for how in radio start; do
	: > "$T/looks"
	svc_said $how
	st=$?
	[ $st -ne 0 ] && said "wifi: the XR829 driver at its last start, from the kernel log:" &&
		said "kernel: [   40.000000] ======== XRADIO WIFI OPEN ========" &&
		said "kernel: [   40.200000] sunxi-wlan soc@03000000:wlan@0: check wlan wlan_power voltage: 1800000" &&
		said "kernel: [   42.300000] [SBUS] sdio probe timeout!" &&
		said "kernel: [   42.300100] [XRADIO] xradio_core_init failed (-110)!" &&
		ok "$how, the radio not up: the driver's kernel lines from its last load" ||
		bad "$how, the radio not up: status $st, said '$(cat "$T/said")'"
	! grep -q 'Firmware Startup Done\|9\.300000\|1\.100000\|usb 1-1\|axp2202' "$T/said" &&
		ok "$how, the radio not up: no line of an earlier load, none of other drivers" ||
		bad "$how, the radio not up: other lines said: '$(grep 'Firmware Startup Done\|9\.300000\|1\.100000\|usb 1-1\|axp2202' "$T/said")'"
	said "wifi: the chip's fw_xr829.bin is damaged on the card (closed/$fw_name): $fw_size bytes, SHA-256 $fw_have; the system's: $fw_size bytes, $fw_sum" &&
		said "wifi: the chip's sdd_xr829.bin is not on the card (closed/$sdd_name)" &&
		said "wifi: the chip's boot_xr829.bin is whole (its SHA-256 is the system's)" &&
		said "wifi: the chip's fw_xr829_bt.bin is whole (its SHA-256 is the system's)" &&
		said "wifi: to put the chip's files back: Update card in the ZyperOS Installer on a computer, or a System Update to a newer system (each checks every file's SHA-256)" &&
		ok "$how, the radio not up: each firmware file whole, damaged (both sums) or missing, and how to put them back" ||
		bad "$how, the radio not up: the firmware's lines: '$(grep "chip's" "$T/said")'"
	[ "$(grep -c '^dmesg$' "$T/looks")" -eq 1 ] && [ "$(grep -c '^sha256sum$' "$T/looks")" -eq 3 ] &&
		ok "$how, the radio not up: the kernel's log read once, each file there summed once" ||
		bad "$how, the radio not up: looks '$(tr '\n' ',' < "$T/looks")'"
	svc stop
done

# The chip ran its firmware (wlan0 there) and still did not come up: the
# kernel lines, and no file read for nothing
mkdir -p "$T/net/wlan0"
cat > "$T/bin/ifconfig" << EOF
#!/bin/sh
echo "ifconfig \$*" >> "$T/actions"
[ "\$*" = "wlan0 up" ] && exit 1
exit 0
EOF
INSMOD_FAIL=
: > "$T/looks"
svc_said radio
st=$?
[ $st -ne 0 ] && said "kernel: [   42.300000] [SBUS] sdio probe timeout!" &&
	! grep -q '^sha256sum$' "$T/looks" && ! grep -q "chip's" "$T/said" &&
	ok "a radio whose chip ran its firmware: the kernel lines, no file's bytes read" ||
	bad "a radio whose chip ran its firmware: status $st, looks '$(tr '\n' ',' < "$T/looks")', said '$(cat "$T/said")'"
svc stop

if [ $fails -gt 0 ]; then
	echo "wifi start and stop: $fails check(s) failed"
	exit 1
fi
echo "wifi start and stop: every check passed"
