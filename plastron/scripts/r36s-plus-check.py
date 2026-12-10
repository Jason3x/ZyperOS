#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""make check-r36s-plus: the R36S Plus on the R36S's card.

The R36S Plus (board R36S Plus-V20 2025-03-18) is the R36S's board with a
720x720 panel, so the R36S's card runs it: r36s-boot.txt's zy_panel=plus
lays its panel's overlay, overlays/panel-plus.dtbo, on the R36S's device
tree, and names the handheld on the kernel's line (zyperos.handheld=r36splus)
so the launcher wears the Plus's profile (src/profile.c).

This holds:
  - overlays/panel-plus.dtbo is dtc's build of panel-plus.dts, and both hold
    the panel's lines as its stock trees have them, written out here by hand
    apart from the script that makes them (r36s-panel.py): the mode, the
    lanes, the format, the 19 init commands with their waits in hex (as
    generic-dsi reads them), and the size, 72 x 72 mm, not the trees' 153 x 85;
  - the card carries it (genimage.cfg; post-image.sh copies panel-*.dtbo);
  - boot-prelude.cmd sets zyperos.handheld=r36splus for zy_panel=plus alone,
    and clears it for a clone board; the R36S's boot tail puts it on the
    kernel's line;
  - the id is a handheld the R36S's image carries (config/handhelds);
  - r36s-boot.txt tells an R36S Plus's owner the line.

Host Python and dtc, no device."""
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
BOARD = os.path.join(ROOT, 'plastron', 'buildroot', 'board', 'r36s')
fails = 0

# The panel's lines, from its stock trees (dArkOSen-R36S's, dArkOSRE-R36's,
# arkos4clone's, the same in all three): an ST7703 (SETEXTC, b9 f1 12 83,
# first after sleep out), 720x720 at 36.5 MHz, four lanes, rgb888. The waits
# are generic-dsi's, in hex: fa is 250 ms after sleep out, 32 is 50 ms after
# display on.
WANT = [
    'G size=72,72 delays=20,150,20,120,20 format=rgb888 lanes=4 flags=0xe03',
    'M clock=36500 horizontal=720,45,4,45 vertical=720,15,3,11 default=1',
    'I seq=11 wait=fa',
    'I seq=b9f11283',
    'I seq=ba338105f90e0e2000000000000000442500900a0000014f01000037',
    'I seq=b82522f063',
    'I seq=bf021100',
    'I seq=b31010282803ff00000000',
    'I seq=c0737350500000127000',
    'I seq=bc46',
    'I seq=cc0b',
    'I seq=b480',
    'I seq=b23c1230',
    'I seq=e307070b0b030b00000000ff00c010',
    'I seq=c13600323277f1cccc77773333',
    'I seq=b50a0a',
    'I seq=b68888',
    'I seq=e9c8100a100fa1801231234786a180470800000d00000000000d00000048028baf4602888888888848138baf5713888888888800000000000000000000000000',
    'I seq=ea9612010101780200000000004f318ba8317588888888884f208ba820648888888888230000010200000000000000000000000000000040a18000000000',
    'I seq=e0000a0f293b3f4239060d10131514151017000a0f293b3f4239060d10131514151017',
    'I seq=29 wait=32',
]


def check(ok, what):
    global fails
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        fails += 1


def read(rel):
    with open(os.path.join(ROOT, rel), encoding='utf-8') as f:
        return f.read().replace('\r\n', '\n')


def described(text):
    """The panel_description strings in a .dts text, in order"""
    m = re.search(r'panel_description\s*=\s*(.*?);', text, re.S)
    return re.findall(r'"([^"]*)"', m.group(1)) if m else []


def main():
    dts = read('plastron/buildroot/board/r36s/overlays/panel-plus.dts')
    lines = described(dts)
    check(lines == WANT, 'panel-plus.dts holds the R36S Plus panel\'s lines as its stock trees have them '
          '(720x720, 36.5 MHz, 19 init commands, waits in hex, 72 x 72 mm)')
    if lines != WANT:
        for k, (a, b) in enumerate(zip(lines + [''] * len(WANT), WANT + [''] * len(lines))):
            if a != b:
                print('       line %d: %r, not %r' % (k + 1, a, b))
    check('compatible = "rocknix,generic-dsi";' in dts and '&internal_display {' in dts,
          'panel-plus.dts is a generic-dsi overlay on the R36S\'s internal_display')
    try:
        out = subprocess.run(['dtc', '-q', '-I', 'dtb', '-O', 'dts',
                              os.path.join(BOARD, 'overlays', 'panel-plus.dtbo')],
                             check=True, capture_output=True, text=True).stdout
        check(described(out) == lines, 'panel-plus.dtbo is dtc\'s build of panel-plus.dts')
        check('target = <&internal_display>;' in out or '__fixups__' in out,
              'panel-plus.dtbo targets internal_display')
    except (OSError, subprocess.CalledProcessError) as e:
        check(False, 'dtc reads panel-plus.dtbo (%s)' % e)

    cfg = read('plastron/buildroot/board/r36s/genimage.cfg')
    check('file overlays/panel-plus.dtbo { image = "panel-plus.dtbo" }' in cfg,
          'genimage.cfg puts overlays/panel-plus.dtbo on the card\'s boot partition')
    post = read('plastron/buildroot/board/r36s/post-image.sh')
    check('"$BOARD_DIR"/overlays/panel-*.dtbo' in post, 'post-image.sh copies the panels\' overlays, panel-plus\'s too')

    pre = [l.rstrip() for l in read('plastron/buildroot/board/r36s/boot-prelude.cmd').split('\n')]
    code = [l for l in pre if not l.lstrip().startswith('#')]
    want = ['setenv zy_handheld', 'if test "${zy_panel}" = "plus"; then',
            '\tsetenv zy_handheld zyperos.handheld=r36splus', 'fi']
    at = next((i for i in range(len(code)) if code[i:i + 4] == want), -1)
    check(at >= 0, 'boot-prelude.cmd: zy_panel=plus, and nothing else, sets zyperos.handheld=r36splus')
    sets = [l for l in code if 'zy_handheld' in l and l.strip() != 'setenv zy_handheld']
    check(sets == ['\tsetenv zy_handheld zyperos.handheld=r36splus'],
          'boot-prelude.cmd names the handheld in that one place')
    imp = next((i for i, l in enumerate(code) if l.startswith('\tenv import ')), -1)
    check(0 <= imp < at, 'boot-prelude.cmd reads r36s-boot.txt (env import) before it looks at zy_panel')
    cl = next((i for i, l in enumerate(code) if l == 'if test -n "${zy_clone}"; then'), -1)
    end = next((i for i in range(cl, len(code)) if code[i] == 'fi'), -1) if cl >= 0 else -1
    check(at < cl and '\tsetenv zy_handheld' in code[cl:end],
          'boot-prelude.cmd: a clone board (zy_clone=, after it) clears it, as its tree is no R36S Plus')
    tail = [l for l in read('plastron/buildroot/board/r36s/boot-slots.cmd').split('\n')
            if l.startswith('setenv bootargs ')]
    check(len(tail) == 1 and tail[0].rstrip().endswith(' ${zy_handheld}"'),
          'boot-slots.cmd puts ${zy_handheld} on the kernel\'s line')

    rows = [l.split('#', 1)[0].split() for l in read('config/handhelds').split('\n')]
    check(['r36splus', 'r36s'] in rows, 'config/handhelds: r36splus is a handheld the R36S\'s image carries')
    prof = read('src/device/r36splus_profile.c')
    check('.id = "r36splus",' in prof and '.panel_w = 720, .panel_h = 720' in prof,
          'src/device/r36splus_profile.c is r36splus, its panel 720x720')

    txt = read('plastron/buildroot/board/r36s/r36s-boot.txt').split('\n')
    check('#zy_panel=plus' in txt, 'r36s-boot.txt shows an R36S Plus\'s owner the line, zy_panel=plus')

    if fails:
        print('r36s-plus-check: %d failed' % fails)
        return 1
    print('r36s-plus-check: all held')
    return 0


if __name__ == '__main__':
    sys.exit(main())
