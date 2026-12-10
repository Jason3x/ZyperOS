#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""make check-brick-pad: the Brick's and the Brick Pro's keys and sticks.

brick-pad (the Brick kernel's patches 0009, 0010, 0039, 0043 and 0057)
reads each handheld's keys from its own device tree node (compatible
"zyperos,brick-pad"), and its sticks where the node names their I2C bus.
This holds:

  - the Brick's node to the table the driver had before patch 0057 (patch
    0039's, with 0010's volume keys): the same 19 pins and codes, so the
    Brick's input device is the same;
  - the Brick Pro's node to TrimUI's input daemon (firmware 1.1.1,
    /usr/trimui/bin/trimui_inputd, not stripped): its pin table at 0x403240
    and their labels at 0x403440, written out here by hand, each label with
    the Brick's code for it, and L3, R3 and HOME on codes the Brick never
    sends (BTN_TRIGGER_HAPPY2 and 3, KEY_HOMEPAGE);
  - the Brick Pro's sticks to that daemon's thread trimui_poll_thread_joy_i2c
    and its defaults (pk_read_cal_config): /dev/i2c-3 (twi3, on PE3/PE4),
    0x29 the left and 0x28 the right (its 0x52 and 0x50 shifted), register
    0xb0, 16 ms, each axis inverted, full scale at 1450 and 2750 about 2048,
    a round dead middle of 0.1, a change of 127 of 32760 reported;
  - the driver itself, built on this computer from the patches with a
    stand-in for the kernel (brick-pad-check/), on both nodes: its probe,
    its polls, the sticks' frames, the gains in sysfs, suspend and resume.

Host Python, dtc and a C compiler; no device."""
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
BOARD = os.path.join(ROOT, 'plastron', 'buildroot', 'board', 'brick')
HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'brick-pad-check')
fails = 0

# input-event-codes.h
CODE = {
    'BTN_SOUTH': 0x130, 'BTN_EAST': 0x131, 'BTN_NORTH': 0x133, 'BTN_WEST': 0x134,
    'BTN_TL': 0x136, 'BTN_TR': 0x137, 'BTN_TL2': 0x138, 'BTN_TR2': 0x139,
    'BTN_SELECT': 0x13a, 'BTN_START': 0x13b, 'BTN_MODE': 0x13c, 'BTN_THUMBL': 0x13d, 'BTN_THUMBR': 0x13e,
    'BTN_DPAD_UP': 0x220, 'BTN_DPAD_DOWN': 0x221, 'BTN_DPAD_LEFT': 0x222, 'BTN_DPAD_RIGHT': 0x223,
    'KEY_VOLUMEDOWN': 114, 'KEY_VOLUMEUP': 115, 'KEY_HOMEPAGE': 172,
    'BTN_TRIGGER_HAPPY1': 0x2c0, 'BTN_TRIGGER_HAPPY2': 0x2c1, 'BTN_TRIGGER_HAPPY3': 0x2c2,
}

# TrimUI's Brick Pro input daemon's pin table (sunxi GPIO numbers, bank * 32
# + pin) and its labels, in its order; POWER is the PMIC's (-1)
TRIMUI_PRO = [
    (109, 'B'), (115, 'Y'), (237, 'SELECT'), (238, 'START'), (113, 'UP'), (110, 'DOWN'), (111, 'LEFT'),
    (112, 'RIGHT'), (108, 'A'), (114, 'X'), (34, 'L'), (241, 'R'), (36, 'L2'), (37, 'R2'), (135, 'L3'),
    (136, 'R3'), (236, 'MENU'), (239, 'F1'), (240, 'F2'), (117, 'VOLUP'), (116, 'VOLDOWN'), (-1, 'POWER'),
    (242, 'HOME'),
]
# Each label's code: the Brick's for its keys, and the three the Brick has
# none of on codes it never sends
PRO_CODE = {
    'A': 'BTN_SOUTH', 'B': 'BTN_EAST', 'X': 'BTN_NORTH', 'Y': 'BTN_WEST', 'L': 'BTN_TL', 'R': 'BTN_TR',
    'L2': 'BTN_TL2', 'R2': 'BTN_TR2', 'SELECT': 'BTN_SELECT', 'START': 'BTN_START', 'MENU': 'BTN_MODE',
    'F1': 'BTN_THUMBL', 'F2': 'BTN_THUMBR', 'UP': 'BTN_DPAD_UP', 'DOWN': 'BTN_DPAD_DOWN',
    'LEFT': 'BTN_DPAD_LEFT', 'RIGHT': 'BTN_DPAD_RIGHT', 'VOLDOWN': 'KEY_VOLUMEDOWN', 'VOLUP': 'KEY_VOLUMEUP',
    'L3': 'BTN_TRIGGER_HAPPY2', 'R3': 'BTN_TRIGGER_HAPPY3', 'HOME': 'KEY_HOMEPAGE',
}
# The daemon's stick defaults: x_min, x_max, x_zero (y the same); its
# deadzone 0.1 of its full scale 32760, a change of more than 0x7f reported
TRIMUI_MIN, TRIMUI_MAX, TRIMUI_ZERO = 1450, 2750, 2048
FULL = 1800


def check(ok, what):
    global fails
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        fails += 1


def read(path):
    with open(path) as f:
        return f.read()


def node_of(dts):
    """The brick-pad node of a device tree source, compiled and printed
    back: its properties, as cells (a list of ints), strings, or True for a
    flag; and the node a phandle names"""
    with tempfile.TemporaryDirectory() as t:
        dtb = os.path.join(t, 'x.dtb')
        subprocess.run(['dtc', '-q', '-I', 'dts', '-O', 'dtb', '-o', dtb, dts], check=True, cwd=os.path.dirname(dts))
        text = subprocess.run(['dtc', '-q', '-s', '-I', 'dtb', '-O', 'dts', dtb], check=True,
                              capture_output=True, text=True).stdout
    phandles, path, props, nodes = {}, [], {}, {}
    for line in text.split('\n'):
        s = line.strip()
        m = re.match(r'^(?:[\w-]+: )?([^=;{]+?)\s*\{$', s)
        if m:
            path.append(m.group(1).strip())
            nodes['/'.join(path)] = {}
            continue
        if s == '};':
            path.pop()
            continue
        if not s.endswith(';') or not path:
            continue
        k, eq, v = s[:-1].partition('=')
        k, v = k.strip(), v.strip()
        here = nodes['/'.join(path)]
        if not eq:
            here[k] = True
        elif v.startswith('<'):
            here[k] = [int(x, 16) for x in re.findall(r'0x[0-9a-f]+', v)]
        else:
            here[k] = re.findall(r'"((?:[^"\\]|\\.)*)"', v.replace('\\0', '", "'))
        if k == 'phandle':
            phandles[here[k][0]] = '/'.join(path)
    pad = [p for p in nodes if p.endswith('/brick-pad')]
    return (nodes[pad[0]] if len(pad) == 1 else None), phandles, nodes


def keys_of(node):
    """(gpio, code, name) for each key of a brick-pad node, and each pin's
    pull cell"""
    cells, codes, names = node.get('key-gpios', []), node.get('linux,codes', []), node.get('key-names', [])
    pins = [cells[i:i + 7] for i in range(0, len(cells), 7)]
    keys = [(p[1] * 32 + p[2], c, n) for p, c, n in zip(pins, codes, names)]
    return keys, [p[4] for p in pins], len(pins) == len(codes) == len(names)


def table_0039():
    """The table brick-pad had before patch 0057: patch 0039's lines"""
    text = read(os.path.join(BOARD, 'linux', 'patches', '0039-The-Brick-s-buttons-with-the-Pixel-2-s-codes.patch'))
    bank = {'B': 1, 'D': 3, 'H': 7}
    out = []
    for m in re.finditer(r'^\+\t\{ P([BDH])\((\d+)\),\s*(\w+),\s*"([^"]+)" \},$', text, re.M):
        out.append((bank[m.group(1)] * 32 + int(m.group(2)), CODE[m.group(3)], m.group(4)))
    return out


def driver_source(tmp):
    """brick-pad.c as the Brick's kernel patches leave it"""
    tree = os.path.join(tmp, 'k')
    os.makedirs(tree)
    subprocess.run(['git', 'init', '-q', tree], check=True)
    for p in sorted(os.listdir(os.path.join(BOARD, 'linux', 'patches'))):
        path = os.path.join(BOARD, 'linux', 'patches', p)
        if 'drivers/input/joystick/brick-pad.c' not in read(path):
            continue
        subprocess.run(['git', 'apply', '--include=drivers/input/joystick/brick-pad.c', path], check=True, cwd=tree)
    return os.path.join(tree, 'drivers', 'input', 'joystick', 'brick-pad.c')


def c_node(name, node, drop=()):
    """A node as harness.c's kprop table"""
    out, rows = [], []
    for i, (k, v) in enumerate(sorted(node.items())):
        if k in drop or k == 'phandle':
            continue
        if v is True:
            rows.append('{ "%s", NULL, 0, NULL, 0 }' % k)
        elif isinstance(v, list) and v and isinstance(v[0], int):
            out.append('static const u32 %s_v%d[] = { %s };' % (name, i, ', '.join(str(x) for x in v)))
            rows.append('{ "%s", %s_v%d, %d, NULL, 0 }' % (k, name, i, len(v)))
        else:
            out.append('static const char *const %s_s%d[] = { %s };'
                       % (name, i, ', '.join('"%s"' % x for x in v) or 'NULL'))
            rows.append('{ "%s", NULL, 0, %s_s%d, %d }' % (k, name, i, len(v)))
    out.append('static const struct kprop %s_p[] = {\n\t%s,\n};' % (name, ',\n\t'.join(rows)))
    out.append('static const struct knode %s = { "%s", %s_p, %d };' % (name.upper(), name, name, len(rows)))
    return '\n'.join(out)


def c_keys(name, keys):
    return ('static const struct { int gpio; unsigned code; const char *name; } %s_KEYS[] = {\n\t%s,\n};\n'
            '#define %s_N %d' % (name, ',\n\t'.join('{ %d, 0x%x, "%s" }' % k for k in keys), name, len(keys)))


def main():
    brick, _, _ = node_of(os.path.join(BOARD, 'dts', 'sun50iw10p1-trimui-brick.dts'))
    pro, phandles, nodes = node_of(os.path.join(BOARD, 'dts', 'sun50iw10p1-trimui-brickpro.dts'))
    check(brick is not None and pro is not None, 'each tree has one brick-pad node')
    if brick is None or pro is None:
        sys.exit(1)
    check(brick.get('compatible') == ['zyperos,brick-pad'] and pro.get('compatible') == ['zyperos,brick-pad'],
          'both are compatible "zyperos,brick-pad"')

    print('the Brick:')
    bkeys, bpull, whole = keys_of(brick)
    old = table_0039()
    check(whole and len(old) == 19, 'its pins, codes and names one for one, 19 of them')
    check(bkeys == old, 'its pins, codes and names, in order, are the driver\'s table before (patch 0039\'s)')
    check(set(bpull) == {1}, 'every pin pulled up, as the driver did')
    check(not any(k.startswith('sticks-') or k.startswith('abs_') or k.startswith('invert-') for k in brick),
          'no sticks')

    print('the Brick Pro:')
    pkeys, ppull, whole = keys_of(pro)
    want = [(g, CODE[PRO_CODE[label]], label) for g, label in TRIMUI_PRO if g >= 0]
    got = sorted((g, c) for g, c, _ in pkeys)
    check(whole and len(pkeys) == 22, 'its pins, codes and names one for one, 22 of them')
    check(got == sorted((g, c) for g, c, _ in want),
          'each of TrimUI\'s pins with the Brick\'s code for its label, and L3, R3, HOME on their own codes')
    check(set(ppull) == {1}, 'every pin pulled up')
    bcodes = {c for _, c, _ in bkeys}
    extra = sorted(c for _, c, _ in pkeys if c not in bcodes)
    check(extra == sorted([CODE['BTN_TRIGGER_HAPPY2'], CODE['BTN_TRIGGER_HAPPY3'], CODE['KEY_HOMEPAGE']]) and
          bcodes < {c for _, c, _ in pkeys}, 'the Brick\'s codes, and three it never sends: L3, R3 and HOME')
    check(CODE['BTN_TRIGGER_HAPPY1'] not in {c for _, c, _ in pkeys}, 'never BTN_TRIGGER_HAPPY1, the Pixel 2\'s MENU')
    by_name = {n: g for g, _, n in pkeys}
    check(by_name.get('L1') == 1 * 32 + 2 and by_name.get('L2') == 1 * 32 + 4 and by_name.get('Home') == 7 * 32 + 18 and
          by_name.get('L3') == 4 * 32 + 7 and by_name.get('R3') == 4 * 32 + 8,
          'L1 PB2 and L2 PB4 (the Brick\'s the other way), HOME PH18, L3 PE7, R3 PE8')
    bus = phandles.get((pro.get('sticks-i2c-bus') or [0])[0], '')
    twi = nodes.get(bus, {})
    pins = next((v for k, v in nodes.items() if k.endswith('/pinctrl@0300b000/twi3@0')), {})
    check(bus.endswith('twi@0x05002c00') and twi.get('status') == ['okay'] and
          pins.get('allwinner,pins') == ['PE3', 'PE4'], 'the sticks on twi3, /dev/i2c-3, on PE3 and PE4')
    check(pro.get('sticks-i2c-addrs') == [0x29, 0x28] and pro.get('sticks-i2c-reg') == [0xb0] and
          pro.get('sticks-poll-interval') == [16], 'the left at 0x29, the right at 0x28, register 0xb0, every 16 ms')
    gp = math.ceil(FULL * 100 / (TRIMUI_MAX - TRIMUI_ZERO))
    gn = math.ceil(FULL * 100 / (TRIMUI_ZERO - TRIMUI_MIN))
    check(all(pro.get('abs_%s-p-tuning' % a) == [gp] and pro.get('abs_%s-n-tuning' % a) == [gn]
              for a in ('x', 'y', 'rx', 'ry')),
          'each axis full scale at TrimUI\'s 2750 and 1450 about 2048: gains %d and %d' % (gp, gn))
    check(all(pro.get('invert-abs%s' % a) is True for a in ('x', 'y', 'rx', 'ry')),
          'every axis inverted, as the daemon reports a higher reading left and up')
    check(pro.get('sticks-deadzone') == [round(FULL * 0.1)] and pro.get('sticks-fuzz') == [round(0x7f * FULL / 32760)],
          'a round dead middle of 0.1 of full scale (180), a fuzz of 127 in 32760 (7)')
    dts = read(os.path.join(BOARD, 'dts', 'sun50iw10p1-trimui-brickpro.dts'))
    check('&brick_pad {' in dts and dts.count('/include/ "sun50iw10p1-trimui-brick.dts"') == 1,
          'the Brick Pro\'s tree gives its own lists over the Brick\'s node, which it includes')

    print('the driver, built on this computer:')
    cc = os.environ.get('CC', 'cc')
    with tempfile.TemporaryDirectory() as t:
        src = driver_source(t)
        text = read(src)
        check('static const struct brick_button buttons[]' not in text and 'PD(12)' not in text,
              'no pin of its own: the tree\'s')
        check('brickpro' not in text.lower(), 'it names no handheld')
        work = os.path.join(t, 'w')
        shutil.copytree(HERE, work)
        shutil.copy(src, os.path.join(work, 'brick-pad.c'))
        mismatch = dict(brick)
        mismatch['linux,codes'] = brick['linux,codes'][:-1]
        with open(os.path.join(work, 'nodes.h'), 'w') as f:
            f.write('/* written by brick-pad-check.py */\n'
                    'struct kprop { const char *name; const u32 *v; int n; const char *const *s; int ns; };\n'
                    'struct knode { const char *name; const struct kprop *p; int n; };\n')
            f.write(c_node('node_brick', brick) + '\n' + c_node('node_brickpro', pro) + '\n')
            f.write(c_node('node_mismatch', mismatch) + '\n' + c_node('node_noaddrs', pro, ('sticks-i2c-addrs',)) + '\n')
            f.write(c_keys('BRICK', bkeys) + '\n' + c_keys('BRICKPRO', pkeys) + '\n')
            f.write('#define BRICKPAD_REG 0x%x\n' % pro['sticks-i2c-reg'][0])
        exe = os.path.join(t, 'harness')
        r = subprocess.run([cc, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
                            '-Wno-missing-field-initializers', '-I', work, '-o', exe, os.path.join(work, 'harness.c')],
                           capture_output=True, text=True)
        check(r.returncode == 0, 'it builds with warnings as errors' + ('' if r.returncode == 0 else ':\n' + r.stderr[-3000:]))
        if r.returncode == 0:
            r = subprocess.run([exe], capture_output=True, text=True)
            print('\n'.join('  ' + l for l in r.stdout.strip().split('\n')))
            check(r.returncode == 0, 'its probe, polls, frames, gains, suspend and resume as above')

    if fails:
        print('check-brick-pad: %d failed' % fails)
        sys.exit(1)
    print('check-brick-pad: all passed')


if __name__ == '__main__':
    main()
