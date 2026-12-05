#!/bin/sh
# Draw the installer's app icons from Zyper's head as ZyperOS keeps it
# (res/web/icon.svg, tools/genzyper.py's), on a lime tile:
#
#   src-tauri/icons/source.svg        Windows and Linux: the tile fills the canvas
#   src-tauri/icons/source-macos.svg  macOS: Apple's 824 of 1024, a clear margin
#   src-tauri/icons/32x32.png 128x128.png 128x128@2x.png icon.png  from source.svg
#   src-tauri/icons/icon.ico          16 to 256, from source.svg
#   src-tauri/icons/icon.icns         16 to 1024, from source-macos.svg
#
#   sh tools/icons.sh
#
# The head is pixel art, a cell a unit of icon.svg's viewBox, so each tile
# holds it at the most whole pixels a cell that fit its size, in the middle
# on a whole pixel. Needs Google Chrome (CHROME= names another), ImageMagick's
# magick, a Python with Pillow (PYTHON= names it) and macOS's iconutil. Run it
# again after the head changes, and commit what it writes.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
ICONS=src-tauri/icons
CHROME=${CHROME:-"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
PYTHON=${PYTHON:-python3}
TILE='#bef23c'
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

icon=$(cat ../res/web/icon.svg)
vb=$(printf '%s' "$icon" | sed -n 's/.*viewBox="\([^"]*\)".*/\1/p')
cells=$(printf '%s' "$vb" | awk '{ print $3 }')
inner=$(printf '%s' "$icon" | sed 's/^<svg[^>]*>//; s/<\/svg>[[:space:]]*$//')

# head <most pixels>: the head's <svg>, as big as whole cells fit in that
head() {
	side=$(( $1 / cells * cells ))
	at=$(( (1024 - side) / 2 ))
	printf '<svg x="%d" y="%d" width="%d" height="%d" viewBox="%s" shape-rendering="crispEdges">%s</svg>' \
		"$at" "$at" "$side" "$side" "$vb" "$inner"
}

cat >"$ICONS/source.svg" <<EOF
<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">
<!-- ZyperOS Installer icon for Windows and Linux: Zyper (ZyperOS res/web/icon.svg, from tools/genzyper.py) on a lime tile filling the canvas; tools/icons.sh writes it -->
<rect x="8" y="8" width="1008" height="1008" rx="226" fill="$TILE"/>
$(head 760)
</svg>
EOF
cat >"$ICONS/source-macos.svg" <<EOF
<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">
<!-- ZyperOS Installer icon for macOS: Zyper (ZyperOS res/web/icon.svg, from tools/genzyper.py) on a lime tile, in Apple's 824 of 1024 with a transparent margin; tools/icons.sh writes it -->
<rect x="100" y="100" width="824" height="824" rx="185" fill="$TILE"/>
$(head 600)
</svg>
EOF

# shot <svg> <png>: the SVG at 1024 x 1024 on a clear ground
shot() {
	cat >"$TMP/page.html" <<EOF
<!doctype html><style>html,body{margin:0;width:1024px;height:1024px;overflow:hidden;background:transparent}img{display:block}</style>
<img src="file://$ROOT/$1" width="1024" height="1024">
EOF
	"$CHROME" --headless=new --disable-gpu --hide-scrollbars --default-background-color=00000000 \
		--allow-file-access-from-files --force-device-scale-factor=1 \
		--virtual-time-budget=4000 --user-data-dir="$TMP/profile" \
		--window-size=1024,1024 --screenshot="$2" "file://$TMP/page.html" >/dev/null 2>&1
	[ -s "$2" ] || { echo "icons: Chrome drew nothing for $1" >&2; exit 1; }
}
shot "$ICONS/source.svg" "$TMP/tile.png"
shot "$ICONS/source-macos.svg" "$TMP/mac.png"

# size <from> <px> <to>
size() { magick "$1" -filter Lanczos -resize "$2x$2" -strip "PNG32:$3"; }
size "$TMP/tile.png" 32 "$ICONS/32x32.png"
size "$TMP/tile.png" 128 "$ICONS/128x128.png"
size "$TMP/tile.png" 256 "$ICONS/128x128@2x.png"
size "$TMP/tile.png" 512 "$ICONS/icon.png"
# The .ico by Pillow, which keeps each size a PNG inside it (magick writes
# the 256 one as a 300 KB bitmap)
for s in 16 24 32 48 64 256; do size "$TMP/tile.png" $s "$TMP/ico-$s.png"; done
"$PYTHON" - "$TMP" "$ICONS/icon.ico" <<'EOF'
import sys
from PIL import Image
sizes = (16, 24, 32, 48, 64, 256)
ims = [Image.open("%s/ico-%d.png" % (sys.argv[1], s)) for s in sizes]
ims[-1].save(sys.argv[2], format="ICO", sizes=[(s, s) for s in sizes], append_images=ims[:-1])
EOF

set=$TMP/icon.iconset
mkdir -p "$set"
for s in 16 32 128 256 512; do
	size "$TMP/mac.png" $s "$set/icon_${s}x$s.png"
	size "$TMP/mac.png" $((s * 2)) "$set/icon_${s}x$s@2x.png"
done
iconutil -c icns "$set" -o "$ICONS/icon.icns"
echo "icons: source.svg, source-macos.svg and the app icons in $ICONS"
