#!/bin/sh
# Wi-Fi's start and stop on the Pixel 2 and the R36S (plastron's px2
# /etc/init.d/wpa_supplicant) against stand-ins for wpa_supplicant, wpa_cli,
# ifconfig, the watcher and wifi-dhcp: start brings up one supplicant with
# its watcher and the DHCP client's owner, and none while one answers; stop
# ends it and takes its PID file away; nothing a start leaves running keeps
# the lock, so a stop right after it returns; two starts at once start one
# supplicant, both succeed, its PID file names it, and a stop after them
# ends it.
#
# The stand-in supplicant does what wpa_supplicant 2.11 does when another one
# already has its control socket: it gives up, and its deinit removes the -P
# file whatever happened (wpa_supplicant_deinit: os_daemonize_terminate), the
# running one's. flock is the computer's (Linux), or where there is none
# (macOS) one in perl that takes the same lock on the descriptor it is
# given. Runs with the computer's sh; the device's is busybox 1.37's ash.
set -u
SCRIPT=$(pwd)/plastron/buildroot/board/px2/rootfs-overlay/etc/init.d/wpa_supplicant
T=$(mktemp -d "${TMPDIR:-/tmp}/wifi-start-check.XXXXXX")
fails=0
mkdir -p "$T/bin" "$T/run" "$T/net/wlan0" "$T/data"
: > "$T/procs"
: > "$T/tries"
: > "$T/dhcp.log"
: > "$T/ifconfig.log"

cleanup() {
	for p in $(cat "$T/procs" 2> /dev/null); do
		kill -9 "$p" 2> /dev/null
	done
	rm -rf "$T"
}
trap cleanup EXIT

ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# wpa_supplicant -B -P FILE: the interface set up first (a moment, as
# nl80211's is), then its control socket. One there already is another
# supplicant's: this one gives up, and as it ends (another moment) its
# deinit removes the -P file. Running, it keeps what it was given but its
# standard ones, as daemon(0, 0) does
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
echo "\$*" >> "$T/ifconfig.log"
EOF
# The watcher: it stays, with what it was given
cat > "$T/bin/watch" << EOF
#!/bin/sh
echo \$\$ >> "$T/procs"
exec sleep 60
EOF
# wifi-dhcp: start leaves wpa_cli in action mode running (-B), with what it
# was given but its standard ones; stop ends it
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
if ! command -v flock > /dev/null 2>&1; then
	cat > "$T/bin/flock" << 'EOF'
#!/bin/sh
exec perl -MFcntl=:flock -e 'open(my $f, ">&=", $ARGV[0]) or die "flock: $!\n"; flock($f, LOCK_EX) or die "flock: $!\n"' "$1"
EOF
fi
chmod +x "$T/bin/"*
PATH="$T/bin:$PATH"
USERDATA_PATH=$T/data
WIFI_RUN=$T/run
WIFI_NET=$T/net
WIFI_WATCH=$T/bin/watch
WIFI_DHCP=$T/bin/dhcp
export PATH USERDATA_PATH WIFI_RUN WIFI_NET WIFI_WATCH WIFI_DHCP
PIDF=$T/run/wpa_supplicant.pid

svc() { sh "$SCRIPT" "$@" > /dev/null 2>&1; }
tries() { grep -c . "$T/tries"; }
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

echo "wifi start and stop (px2 init.d/wpa_supplicant):"

svc start &
finish $!
named && [ $st1 -eq 0 ] && [ "$(tries)" -eq 1 ] &&
	ok "start: one supplicant, its PID file names it" ||
	bad "start: status $st1, $(tries) supplicant(s) started, PID file '$(cat "$PIDF" 2> /dev/null)'"
grep -qx "wlan0 up" "$T/ifconfig.log" && grep -qx "wlan0 start" "$T/dhcp.log" &&
	[ -s "$T/run/wifi-watch.pid" ] &&
	ok "start: wlan0 up, the DHCP client's owner and the watcher beside it" ||
	bad "start: ifconfig '$(cat "$T/ifconfig.log")', wifi-dhcp '$(cat "$T/dhcp.log")'"

svc start &
finish $!
[ $st1 -eq 0 ] && [ "$(tries)" -eq 1 ] && named &&
	ok "a start with one answering: no second" ||
	bad "a start with one answering: status $st1, $(tries) supplicant(s) started"

svc stop &
finish $!
if [ $st1 -eq 143 ]; then
	bad "stop still waiting 10 s in: something the start left running holds the lock"
else
	ok "stop returns: nothing the start left running holds the lock"
fi
gone && [ ! -e "$PIDF" ] && grep -qx "wlan0 stop" "$T/dhcp.log" &&
	grep -qx "wlan0 down" "$T/ifconfig.log" &&
	ok "stop: the supplicant ended, its PID file gone, the DHCP client's owner ended, wlan0 down" ||
	bad "stop: supplicant $([ -d "$T/sock" ] && echo running || echo ended), PID file $([ -e "$PIDF" ] && echo kept || echo gone)"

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

if [ $fails -gt 0 ]; then
	echo "wifi start and stop: $fails check(s) failed"
	exit 1
fi
echo "wifi start and stop: every check passed"
