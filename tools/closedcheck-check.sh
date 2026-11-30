#!/bin/sh
# make check-brick-closed: the Brick's closed files, from the one list of them
# (plastron/buildroot/board/brick/closed-files.txt), as everything that reads
# it reads it.
#
#   - The Brick's start checking them (board/brick/rootfs-overlay/etc/init.d/
#     brick, closed_check) against the lists its image carries, over a
#     made-up card: all there passes; one missing, one cut short, an empty
#     folder or no list fails and names what is wrong.
#   - The list itself well made (closed-files.sh verify): its names on the
#     card are their sums', its URLs https; a list that breaks a rule is
#     refused.
#   - The packages' side (closed-files.sh check, link, list): their check,
#     the system's links, and the image's lists, which are what init.d/brick
#     reads and what System Update's list carries (tools/update-pack.py
#     --closed): each file's name, sum and URL as the list has them, in a
#     format-2 list.
#   - make brick-fetch (plastron/scripts/fetch-brick-inputs.sh), with a
#     stand-in for curl: it asks each file's URL, puts it at its path in its
#     package's folder, and stops on one that is not the list's.
# The installer reads the same list (installer/src-tauri/build.rs; its test
# the_list_is_plastrons holds it to every line).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CL=$ROOT/plastron/buildroot/board/brick/closed-files.sh
INIT=$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick
T=$(mktemp -d "${TMPDIR:-/tmp}/closedcheck.XXXXXX")
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
check() { (BRICK_INIT_TEST=1 CLOSED_LISTS=$T/lists CLOSED_DIR=$T/closed; . "$INIT"; closed_check); }
sum() { if command -v sha256sum > /dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
rows() { grep -v '^[[:space:]]*\(#\|$\)' "$1"; }

# --- the start's check ---------------------------------------------------------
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

# The lists as the packages write them now: size, name on the card, sum, URL
mkdir -p "$T/closed"
printf 'egl' > "$T/closed/0123456789abcdef-libEGL.so"
printf '3 0123456789abcdef-libEGL.so 0123456789abcdef%s https://example.invalid/libEGL.so\n' \
	"$(printf '0%.0s' $(seq 48))" > "$T/lists/pvr-ge8300.list"
out=$(check) && [ -z "$out" ] && ok "a list with sums and URLs: it reads the size and the name" ||
	bad "a list with sums and URLs: '$out'"

# --- the one list --------------------------------------------------------------
LIST=$ROOT/plastron/buildroot/board/brick/closed-files.txt
sh "$CL" verify && ok "closed-files.txt is well made" || bad "closed-files.txt: closed-files.sh verify fails"
bad_list() { # bad_list WHAT SED: the real list changed by SED is refused
	rows "$LIST" | sed "$2" > "$T/bad.txt"
	CLOSED_FILES=$T/bad.txt sh "$CL" verify 2> /dev/null && bad "a list with $1 passes" || ok "a list with $1 is refused"
}
bad_list "a name on the card that is not its sum's" '1s/ [0-9a-f]\{16\}-/ 0000000000000000-/'
bad_list "an http URL" '1s|https://|http://|'
bad_list "a line twice" '2p'
bad_list "four fields" '1s/ [^ ]*$//'

# --- the packages, the image's lists, the start and System Update ------------------
# Made-up files (the real ones are never here), in a list as closed-files.txt
# has them
mkdir -p "$T/site/gpu/lib64/firmware" "$T/site/xr" "$T/one"
printf 'egl' > "$T/site/gpu/lib64/libEGL.so"
printf 'gpu firmware' > "$T/site/gpu/lib64/firmware/rgx.fw.22.102.54.38"
printf 'wifi' > "$T/site/xr/fw_xr829.bin"
row() { # row PACKAGE PATH FILE
	s=$(sum "$3" | cut -c1-64)
	echo "$1 $2 $s $(echo "$s" | cut -c1-16)-${2##*/} https://example.invalid/$1/$2"
}
{
	echo "# a made-up list"
	row pvr-ge8300 lib64/libEGL.so "$T/site/gpu/lib64/libEGL.so"
	row pvr-ge8300 lib64/firmware/rgx.fw.22.102.54.38 "$T/site/gpu/lib64/firmware/rgx.fw.22.102.54.38"
	row xr829-firmware fw_xr829.bin "$T/site/xr/fw_xr829.bin"
} > "$T/one/closed-files.txt"
export CLOSED_FILES=$T/one/closed-files.txt

sh "$CL" check pvr-ge8300 "$T/site/gpu" && ok "the package's check passes its own files" ||
	bad "the package's check fails its own files"
printf 'not egl' > "$T/site/gpu/lib64/libEGL.so"
sh "$CL" check pvr-ge8300 "$T/site/gpu" 2> /dev/null && bad "the package's check passes another file" ||
	ok "the package's check stops on a file that is not the list's"
printf 'egl' > "$T/site/gpu/lib64/libEGL.so"

mkdir -p "$T/image" "$T/card/closed"
{ sh "$CL" list pvr-ge8300 "$T/site/gpu" > "$T/image/pvr-ge8300.list" &&
  sh "$CL" list xr829-firmware "$T/site/xr" > "$T/image/xr829-firmware.list"; } || bad "the image's lists"
fwname=$(rows "$CLOSED_FILES" | awk '$2 == "fw_xr829.bin" { print $4 }')
sh "$CL" link xr829-firmware fw_xr829.bin "$T/image/fw_xr829.bin" &&
	[ "$(readlink "$T/image/fw_xr829.bin")" = "/boot/closed/$fwname" ] &&
	ok "the system's link goes to the file's name on the card" || bad "the link: $(readlink "$T/image/fw_xr829.bin")"
sh "$CL" link xr829-firmware nothing.bin "$T/image/nothing" 2> /dev/null && bad "a link for a file the list does not have" ||
	ok "no link for a file the list does not have"

# The card as the installer or System Update fills it: the start passes it
rows "$CLOSED_FILES" | while read -r pkg path s name url; do
	case $pkg in
	pvr-ge8300) cp "$T/site/gpu/$path" "$T/card/closed/$name" ;;
	*) cp "$T/site/xr/$path" "$T/card/closed/$name" ;;
	esac
done
out=$(BRICK_INIT_TEST=1 CLOSED_LISTS=$T/image CLOSED_DIR=$T/card/closed; . "$INIT"; closed_check) && [ -z "$out" ] &&
	ok "init.d/brick passes a card filled by the list's names" || bad "init.d/brick on the list's card: '$out'"

# System Update's list: a closed line each, its sum, name and URL the list's
mkdir -p "$T/sys/boot"
printf 'root' > "$T/sys/root.squashfs"
printf 'kernel' > "$T/sys/boot/Image"
pack() { python3 "$ROOT/tools/update-pack.py" --kind system --payload "$T/sys" --version 0.1.0 --device brick \
	--min-system 0.1.0 --out "$T/rel" --closed "$T/image" > /dev/null 2>&1; }
pack || bad "update-pack with the image's lists"
want=$(rows "$CLOSED_FILES" | awk '{ print $3, $4, $5 }' | sort)
got=$(sed -n 's/^closed \([^ ]*\) [0-9]* \(.*\)$/\1 \2/p' "$T/rel/ZyperOS-brick-system.txt.unsigned" | sort)
[ "$got" = "$want" ] && [ "$(head -1 "$T/rel/ZyperOS-brick-system.txt.unsigned")" = "zyperos-update 2" ] &&
	ok "System Update's list names each file as the list does, in format 2" || bad "System Update's list: '$got'"
printf '3 0123456789abcdef-libEGL.so %s https://example.invalid/x\n' "$(printf 'f%.0s' $(seq 64))" > "$T/image/bad.list"
pack && bad "update-pack packs a name that is not its sum's" || ok "update-pack refuses a name that is not its sum's"
rm "$T/image/bad.list"

# --- make brick-fetch ----------------------------------------------------------------
# With a stand-in for curl: each list URL served from the made-up files, the
# Khronos headers as anything
mkdir -p "$T/bin" "$T/pub/pvr-ge8300/lib64/firmware" "$T/pub/xr829-firmware"
cp "$T/site/gpu/lib64/libEGL.so" "$T/pub/pvr-ge8300/lib64/"
cp "$T/site/gpu/lib64/firmware/rgx.fw.22.102.54.38" "$T/pub/pvr-ge8300/lib64/firmware/"
cp "$T/site/xr/fw_xr829.bin" "$T/pub/xr829-firmware/"
cat > "$T/bin/curl" <<'CURL'
#!/bin/sh
# A stand-in for curl -fsSL --retry 3 -o OUT URL
for url; do :; done
while [ $# -gt 0 ]; do [ "$1" = -o ] && out=$2; shift; done
echo "$url" >> "$ASKED"
case $url in
https://example.invalid/*) cp "$PUB/${url#https://example.invalid/}" "$out" ;;
*) echo header > "$out" ;;
esac
CURL
chmod +x "$T/bin/curl"
fetch() { PATH=$T/bin:$PATH ASKED=$T/asked PUB=$T/pub BRICK_GPU=$T/gpu BRICK_XR829=$T/xr \
	sh "$ROOT/plastron/scripts/fetch-brick-inputs.sh" > /dev/null 2>&1; }
fetch && cmp -s "$T/gpu/lib64/firmware/rgx.fw.22.102.54.38" "$T/site/gpu/lib64/firmware/rgx.fw.22.102.54.38" &&
	cmp -s "$T/xr/fw_xr829.bin" "$T/site/xr/fw_xr829.bin" && ok "make brick-fetch puts each file in its package's folder" ||
	bad "make brick-fetch did not get the files"
[ "$(grep -c '^https://example.invalid/' "$T/asked")" = 3 ] && ok "  ...from each one's own URL" ||
	bad "  ...it asked: $(tr '\n' ' ' < "$T/asked")"
printf 'other wifi' > "$T/pub/xr829-firmware/fw_xr829.bin"
rm -rf "$T/gpu" "$T/xr"
fetch && bad "make brick-fetch takes a file that is not the list's" || ok "make brick-fetch stops on a file that is not the list's"
unset CLOSED_FILES

rm -rf "$T"
if [ $fails -gt 0 ]; then
	echo "check-brick-closed: $fails failed"
	exit 1
fi
echo "check-brick-closed: all passed"
