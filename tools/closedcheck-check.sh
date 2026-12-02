#!/bin/sh
# make check-brick-closed: the Brick's start checking its closed files
# (plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick,
# closed_check) against the lists its image carries, over a made-up card: all
# there passes; one missing, one cut short, an empty folder or no list fails
# and names what is wrong. And why, for the card: closed_report's lines, and
# ZyperOS's init putting them on the games partition (no_start_note).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/closedcheck.XXXXXX")
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
check() { (BRICK_INIT_TEST=1 CLOSED_LISTS=$T/lists CLOSED_DIR=$T/closed; . "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick"; closed_check); }

mkdir -p "$T/lists" "$T/closed"
printf 'egl' > "$T/closed/libEGL.so"
printf 'firmware' > "$T/closed/rgx.fw.22.102.54.38"
printf 'wifi!' > "$T/closed/fw_xr829.bin"
printf '3 libEGL.so\n8 rgx.fw.22.102.54.38\n' > "$T/lists/pvr-ge8300.list"
printf '5 fw_xr829.bin\n' > "$T/lists/xr829-firmware.list"

out=$(check) && [ -z "$out" ] && ok "all there: it passes, quietly" || bad "all there: '$out'"

printf 'fir' > "$T/closed/rgx.fw.22.102.54.38"
out=$(check); [ $? -ne 0 ] && [ "$out" = "rgx.fw.22.102.54.38" ] && ok "one cut short: it fails, naming it" ||
	bad "cut short: '$out'"
printf 'firmware' > "$T/closed/rgx.fw.22.102.54.38"

rm "$T/closed/fw_xr829.bin"
out=$(check); [ $? -ne 0 ] && [ "$out" = "fw_xr829.bin" ] && ok "one missing: it fails, naming it" ||
	bad "missing: '$out'"

rm -r "$T/closed"
out=$(check); [ $? -ne 0 ] && [ "$out" = "libEGL.so" ] && ok "no folder: it fails at the first file" ||
	bad "no folder: '$out'"

rm "$T/lists/"*.list
out=$(check); [ $? -ne 0 ] && [ "$out" = "(no list of them)" ] && ok "no lists in the image: it fails, and says so" ||
	bad "no lists: '$out'"

# Why, for the card's zyperos-no-start.txt (closed_report): each listed file
# with its listed size and the card's, and the boot partition's mount as the
# start saw it
report() { (BRICK_INIT_TEST=1 CLOSED_LISTS=$T/lists CLOSED_DIR=$T/boot/closed; . "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick"; closed_report "$@"); }
mkdir -p "$T/boot/closed"
printf 'egl' > "$T/boot/closed/libEGL.so"
printf 'fir' > "$T/boot/closed/rgx.fw.22.102.54.38"
printf '3 libEGL.so\n8 rgx.fw.22.102.54.38\n' > "$T/lists/pvr-ge8300.list"
printf '5 fw_xr829.bin\n' > "$T/lists/xr829-firmware.list"
out=$(report rgx.fw.22.102.54.38 32 "mount: mounting /dev/mmcblk0p1 on /boot failed: Invalid argument")
has() { printf '%s\n' "$out" | grep -q -F -x -- "$1"; }
has "ZyperOS could not start: the closed files check failed at rgx.fw.22.102.54.38." &&
	ok "report: names the file the check stopped at" || bad "report: no first line in '$out'"
has "status 32: mount: mounting /dev/mmcblk0p1 on /boot failed: Invalid argument" &&
	ok "report: the boot partition's mount, its status and message" || bad "report: no mount line in '$out'"
has "  libEGL.so: 3, 3 ok" && has "  rgx.fw.22.102.54.38: 8, 3" && has "  fw_xr829.bin: 5, not there" &&
	ok "report: every listed file, whole, cut short and not there" || bad "report: file lines in '$out'"
has "--- $T/boot/closed ---" && has "--- end ---" &&
	ok "report: the folder's listing, to its end" || bad "report: no listing or end in '$out'"
out=$(report libEGL.so 0)
has "status 0" && ok "report: a mount that worked, no message" || bad "report: status 0 in '$out'"

# ZyperOS's init copies the report to the top of the card's games partition
# (package/zyperos/zyperos.init, no_start_note), once the card is mounted,
# and never deletes one there
INIT=$ROOT/plastron/buildroot/package/zyperos/zyperos.init
sed -n '/^no_start_note() {$/,/^}$/p' "$INIT" > "$T/note.sh"
grep -q '^no_start_note() {' "$T/note.sh" || bad "no no_start_note in $INIT"
note() { (CARD=$T/card ZYPEROS_NO_START_NOTE=$T/why.txt ZYPEROS_MOUNTS=$T/mounts; . "$T/note.sh"; no_start_note); }
mkdir -p "$T/card"
echo "the report" > "$T/why.txt"
echo "/dev/mmcblk0p5 $T/card exfat rw,noatime 0 0" > "$T/mounts"
note; [ "$(cat "$T/card/zyperos-no-start.txt" 2>/dev/null)" = "the report" ] && [ ! -e "$T/card/zyperos-no-start.new" ] &&
	ok "note: the report on the card, whole" || bad "note: not copied to the card"
rm -f "$T/card/zyperos-no-start.txt"
: > "$T/mounts"
note; [ ! -e "$T/card/zyperos-no-start.txt" ] && ok "note: a card not mounted gets nothing" ||
	bad "note: written to a card not mounted"
echo "/dev/mmcblk0p5 $T/card exfat rw,noatime 0 0" > "$T/mounts"
echo "an old report" > "$T/card/zyperos-no-start.txt"
rm "$T/why.txt"
note; [ "$(cat "$T/card/zyperos-no-start.txt")" = "an old report" ] &&
	ok "note: no report this start, the card's old one kept" || bad "note: the card's old report changed"

rm -rf "$T"
if [ $fails -gt 0 ]; then
	echo "check-brick-closed: $fails failed"
	exit 1
fi
echo "check-brick-closed: all passed"
