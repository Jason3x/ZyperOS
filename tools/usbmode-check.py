#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-usbmode: MENU > USB File Transfer asks Web Portal or Flash Drive
first only when Flash Drive can take the card (DESIGN.md 11.18), and
otherwise opens File Transfer, as it always did.

The real launcher (build-native/zyperos, make native) in desk mode's dummy
window, as the Pixel 2, on tools/desk's sample card, with desk mode's
stand-in cable (src/device/deskcable.h) and a stand-in for the image's
/etc/zyperos/system (ZYPEROS_SYSTEM_FILE: whether the image has usbdrive).
Each walk answers Computer Connected with B (Charge Only), opens MENU, goes
to Connections and its USB File Transfer row, and presses A:

  - a computer on the cable, usbdrive in the image: the menu closes and the
    question is up over the shelf, its heading the row's name, the cursor on
    Web Portal; Down goes to Flash Drive and round again; B closes it to the
    shelf and opens nothing; asked again, A on Web Portal opens File
    Transfer over the cable;
  - the same computer, an image with no usbdrive: no question, File Transfer
    opens at once, as before;
  - a charger on the cable (no computer), usbdrive in the image: the row is
    Wi-Fi File Transfer's; A asks nothing.

Every wait is for an event, never a time or a count of frames
(tools/deskwalk.py): the panel a key lands on, as desk's `state` says it, or a
line of the launcher's log. Flash Drive is never chosen here: it leaves
ZyperOS for usbdrive through files in /tmp (usb_drive, as from Computer
Connected's tile, whose path check-usblink and check-usbhold hold).

    python3 tools/usbmode-check.py          (make check-usbmode, after make native)
    python3 tools/usbmode-check.py --binary PATH    another launcher's walk
"""
import argparse
import importlib.machinery
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADING = 'USB File Transfer'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


dw = module('deskwalk', ROOT / 'tools/deskwalk.py')
desk = module('desk', ROOT / 'tools/desk')


def put(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


def cable(root, peer):
    """The stand-in cable: `peer` on the port's PHY, the link not bound"""
    put(root / 'peer', peer + '\n')
    put(root / 'gadget/UDC', '\n')
    put(root / 'udc/fake.udc/state', 'not attached\n')
    put(root / 'udc/fake.udc/soft_connect', '')
    put(root / 'net/usb0/carrier', '0\n')
    put(root / 'address', '0\n')
    put(root / 'answers', '0\n')


class Start:
    """One launcher as the Pixel 2 on a copy of the sample card"""

    def __init__(self, binary, tmp, base, name, peer, has, device='pixel2'):
        self.name = name
        card = tmp / f'card-{name}'
        shutil.copytree(base, card, symlinks=True)
        root = tmp / f'cable-{name}'
        if peer:
            cable(root, peer)
        system = tmp / f'system-{name}'
        put(system, f'has {has}\n')
        self.sock = Path(tempfile.gettempdir()) / f'zyperos-usbmode-{os.getpid()}-{name}.sock'
        self.log = tmp / f'{name}.log'
        flags = tmp / f'flags-{name}'
        flags.mkdir()
        env = desk.card_env(card, None)
        env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
                   ZYPEROS_DESK_SOCK=str(self.sock), ZYPEROS_FLAG_DIR=str(flags),
                   ZYPEROS_CTL_DIR=str(tmp / f'ctl-{name}'), ZYPEROS_SYSTEM_FILE=str(system))
        if peer:
            env['ZYPEROS_DESK_CABLE'] = str(root)
        env.pop('ZYPEROS_HEADLESS', None)
        self.out = open(self.log, 'w')
        self.proc = subprocess.Popen([str(binary), '--device', device], env=env,
                                     stdout=self.out, stderr=subprocess.STDOUT)
        self.walk = dw.Walk(self.sock, self.proc, self.log)

    def mark(self):
        return len(self.walk.text())

    def said(self, pattern, after=0):
        return re.search(pattern, self.walk.text()[after:]) is not None

    def stop(self):
        try:
            if self.proc.poll() is None:
                dw.ask(self.sock, 'quit')
                self.proc.wait(timeout=10)
        except (OSError, ValueError, subprocess.TimeoutExpired):
            pass
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        self.out.close()
        if self.sock.exists():
            self.sock.unlink()
        if fails:
            print(f'    the log: {self.log}')


def shelf(w):
    return w.at('systems') or w.at('games')


def to_row(w, row):
    """MENU from the shelf, R1 to Connections, Down to `row`: True there"""
    if not w.step('menu', None, then=lambda: w.state().get('screen', '') not in ('', 'systems', 'games')):
        return False
    for _ in range(8):
        if w.at('Connections'):
            break
        w.step('r1', None, then=lambda: True)
    return w.at('Connections') and w.to('down', row, 'Connections', most=16)


def asked(s, after):
    return s.said(r'usb: USB File Transfer asks Web Portal or Flash Drive', after)


def computer_walk(binary, tmp, base):
    s = Start(binary, tmp, base, 'computer', 'computer', 'usbdrive usbdrive-hold')
    name = 'a computer on the cable, usbdrive in the image'
    print(f'{name}:')
    try:
        w = s.walk
        check(w.up('Computer Connected'), f'{name}: Computer Connected asks at the plug')
        check(w.step('b', None, then=lambda: shelf(w)), f'{name}: B, Charge Only, back to the shelf')
        check(to_row(w, HEADING), f'{name}: MENU > Connections, the cursor on {HEADING}')
        m = s.mark()
        ok = w.step('a', HEADING, 'Web Portal')
        check(ok and asked(s, m), f'{name}: A: the question up, its heading {HEADING}, the cursor on Web Portal '
                                  f'({w.state().get("screen")!r}, {w.state().get("focus")!r})')
        check(not s.said(r'xfer: opened', m), f'{name}: nothing opened before an answer')
        if ok:
            check(w.step('down', HEADING, 'Flash Drive'), f'{name}: Down: Flash Drive')
            check(w.step('down', HEADING, 'Web Portal'), f'{name}: Down again: round to Web Portal')
            check(w.step('b', None, then=lambda: shelf(w)) and
                  dw.until(lambda: s.said(r'usb: USB File Transfer: closed, nothing chosen', m), 5),
                  f'{name}: B: back to the shelf, nothing chosen')
            check(not s.said(r'xfer: opened', m), f'{name}: and nothing opened')
            check(to_row(w, HEADING), f'{name}: MENU again, the same row')
            m = s.mark()
            check(w.step('a', HEADING, 'Web Portal'), f'{name}: A asks again (asked every time)')
            w.press('a')
            check(dw.until(lambda: s.said(r'xfer: opened in \d+ ms', m)) and
                  s.said(r'usb: USB File Transfer: Web Portal', m),
                  f'{name}: A on Web Portal: File Transfer opens over the cable')
            w.press('b')
            check(dw.until(lambda: s.said(r'xfer: closed', m)), f'{name}: B closes it')
    finally:
        s.stop()


def plain_walk(binary, tmp, base, key, name, peer, has, plug):
    """A on the row asks nothing: File Transfer opens, as before"""
    s = Start(binary, tmp, base, key, peer, has)
    print(f'{name}:')
    try:
        w = s.walk
        if plug:
            check(w.up('Computer Connected'), f'{name}: Computer Connected asks at the plug')
            check(w.step('b', None, then=lambda: shelf(w)), f'{name}: B, Charge Only, back to the shelf')
        else:
            check(w.up() and dw.until(lambda: shelf(w)), f'{name}: the shelf, nothing asked at the plug')
        check(to_row(w, HEADING), f'{name}: MENU > Connections, the cursor on {HEADING} (the cable\'s row)')
        m = s.mark()
        w.press('a')
        # Whichever A does comes in the log: File Transfer's open, or the
        # question
        dw.until(lambda: s.said(r'xfer: opened in \d+ ms', m) or asked(s, m))
        check(s.said(r'xfer: opened in \d+ ms', m) and not asked(s, m),
              f'{name}: A opens File Transfer at once and asks nothing '
              f'({w.state().get("screen")!r}, {w.state().get("focus")!r})')
        w.press('b')
        check(dw.until(lambda: s.said(r'xfer: closed', m)), f'{name}: B closes it')
    finally:
        s.stop()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--binary', default=str(ROOT / 'build-native/zyperos'))
    args = ap.parse_args()
    binary = Path(args.binary)
    if not binary.is_file():
        print('check-usbmode: no build-native/zyperos (make native)')
        return 1
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-usbmode-'))
    try:
        base = tmp / 'base'
        desk.make_card(base, 'pixel2', False)
        computer_walk(binary, tmp, base)
        plain_walk(binary, tmp, base, 'nodrive', 'a computer on the cable, no usbdrive in the image',
                   'computer', 'hostapd', True)
        # The Pixel 2's row is the cable's whenever its port is not a host
        # (plat_cable_link): with a charger on it, or nothing
        plain_walk(binary, tmp, base, 'charger', 'a charger on the cable, usbdrive in the image',
                   'charger', 'usbdrive usbdrive-hold', False)
        plain_walk(binary, tmp, base, 'nothing', 'nothing on the port, usbdrive in the image',
                   'none', 'usbdrive usbdrive-hold', False)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-usbmode: {len(fails)} FAILED (the cards and logs kept in {tmp})')
        return 1
    print('check-usbmode: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
