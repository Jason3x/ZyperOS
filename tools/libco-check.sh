#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-libco: the libco ScummVM's core is built with keeps d8-d15 across
# co_switch on aarch64 (tools/libco-check.c says why that matters).
#
# mk/build-scummvm.sh builds the core with libretro-common at COMMON_PIN,
# its backend's pin, whose libco/aarch64.c lost d8-d15 at every switch, and
# puts mk/patches/scummvm-libco-aarch64-fpregs.patch over that file. The
# patch carries the whole file as its context, so both files come out of it
# here with no network: the side before must be the pin's own file (its
# sha256), and the build script must still use that pin and apply the patch.
# Then tools/libco-check.c is built with each and run: with the pin's file it
# must fail, which shows the check sees the fault the shipped core had; with
# the patched one it must pass.
#
# The code under test is aarch64's, so it runs on an aarch64 computer (a Mac
# with Apple silicon, CI's macOS job), or elsewhere with aarch64-linux-gnu-gcc
# and qemu-aarch64; without either it says it skipped.
set -u
cd "$(dirname "$0")/.."

PATCH=mk/patches/scummvm-libco-aarch64-fpregs.patch
BUILD=mk/build-scummvm.sh
# libretro/libretro-common 879c8d5's libco/aarch64.c, the file the patch is for
PIN=879c8d507b0b52e77e27d759239c2b5df1e26dfd
PIN_FILE_SHA=7b4cfb0a272788005451106e2b005b383070ec2b0eaf6ccb5adef9814206b4c8
D=build-native/libco-check
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
sha() {
	if command -v sha256sum > /dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

rm -rf "$D"
mkdir -p "$D/before" "$D/after" || exit 1

grep -q "^COMMON_PIN=$PIN " "$BUILD" \
	&& ok "$BUILD builds with libretro-common $PIN, the pin the patch is for" \
	|| bad "$BUILD's COMMON_PIN is not $PIN: make the patch again against the new pin's libco/aarch64.c"
grep -q 'scummvm-libco-aarch64-fpregs.patch' "$BUILD" \
	&& ok "$BUILD applies $PATCH" \
	|| bad "$BUILD does not apply $PATCH"

# One hunk from line 1 of each side: every line of both files is in it
awk -v b="$D/before/aarch64.c" -v a="$D/after/aarch64.c" '
	/^@@ / { n++; if ($2 !~ /^-1,/ || $3 !~ /^\+1,/) bad = 1; inh = 1; next }
	!inh { next }
	/^ / { s = substr($0, 2); print s > b; print s > a; next }
	/^-/ { print substr($0, 2) > b; next }
	/^\+/ { print substr($0, 2) > a; next }
	/^\\/ { next }
	{ bad = 1 }
	END { exit (n == 1 && !bad) ? 0 : 1 }' "$PATCH" \
	&& ok "$PATCH is one hunk with both files whole" \
	|| bad "$PATCH is not one whole-file hunk (diff -U 9999): both files cannot be made from it"
[ "$(sha "$D/before/aarch64.c")" = "$PIN_FILE_SHA" ] \
	&& ok "its side before is libretro-common ${PIN%"${PIN#???????}"}'s libco/aarch64.c" \
	|| bad "its side before is not libretro-common's libco/aarch64.c at $PIN"

# How to build and run aarch64 code here, if at all
case $(uname -m) in
arm64|aarch64) CC=${CC:-cc}; RUN= ;;
*)
	if command -v aarch64-linux-gnu-gcc > /dev/null 2>&1 && command -v qemu-aarch64 > /dev/null 2>&1; then
		CC="aarch64-linux-gnu-gcc -static"; RUN=qemu-aarch64
	elif command -v aarch64-linux-gnu-gcc > /dev/null 2>&1 && command -v qemu-aarch64-static > /dev/null 2>&1; then
		CC="aarch64-linux-gnu-gcc -static"; RUN=qemu-aarch64-static
	else
		echo "  skipped running co_switch: not an aarch64 computer, and no aarch64-linux-gnu-gcc with qemu-aarch64"
		[ "$fails" = 0 ] || { echo "check-libco: $fails failed"; exit 1; }
		exit 0
	fi ;;
esac

# libco.h's interface as libretro-common declares it, without its
# retro_common_api.h; LIBCO_C is set by aarch64.c itself
for side in before after; do
	cat > "$D/$side/libco.h" <<'EOF'
#ifndef LIBCO_H
#define LIBCO_H
#ifdef LIBCO_C
#define thread_local
#endif
typedef void *cothread_t;
cothread_t co_active(void);
cothread_t co_create(unsigned int, void (*)(void));
void co_delete(cothread_t);
void co_switch(cothread_t);
#endif
EOF
	# HAVE_POSIX_MEMALIGN: the file's other way, memalign, is not on a Mac
	$CC -O2 -DHAVE_POSIX_MEMALIGN=1 -I"$D/$side" -o "$D/$side/libco-check" \
		tools/libco-check.c "$D/$side/aarch64.c" > "$D/$side/cc.log" 2>&1 \
		|| { cat "$D/$side/cc.log"; bad "tools/libco-check.c with the $side file does not build"; }
done

if [ -x "$D/before/libco-check" ]; then
	if $RUN "$D/before/libco-check"; then
		bad "libretro-common ${PIN%"${PIN#???????}"}'s co_switch passed: the check no longer sees the fault the shipped core had"
	else
		ok "libretro-common ${PIN%"${PIN#???????}"}'s co_switch loses d8-d15, as the core built with it did"
	fi
fi
if [ -x "$D/after/libco-check" ]; then
	$RUN "$D/after/libco-check" \
		&& ok "the patched co_switch keeps d8-d15, the file mk/build-scummvm.sh builds" \
		|| bad "the patched co_switch loses d8-d15"
fi

[ "$fails" = 0 ] || { echo "check-libco: $fails failed"; exit 1; }
echo "check-libco: ok"
