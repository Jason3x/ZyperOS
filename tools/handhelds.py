#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The handhelds in the tree (config/handhelds), for the tools that name
every one, and the check that every list of them agrees.

    from handhelds import ids          the ids, in config/handhelds' order
    from handhelds import panel        a handheld's panel as the launcher reads it
    python3 tools/handhelds.py list    one a line
    python3 tools/handhelds.py header  src/device/handhelds.h as it should be
    python3 tools/handhelds.py check   make check-devicegen runs it

check fails, saying what to do, when:
  - config/handhelds has a line that is not one id, or an id twice;
  - a handheld has no src/device/<id>_profile.c, <id>_build.c, sd/<id>/ or
    config/device/<id>.mk and .system;
  - a src/device/*_profile.c or *_build.c, or a config/device file, is a
    handheld's that config/handhelds does not list (desktop_profile.c is
    the host's, not a handheld's);
  - config/devices (the released ones) names one that is not listed;
  - src/device/handhelds.h is not what config/handhelds says (make
    device-files writes it)."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIST = ROOT / "config" / "handhelds"
HEADER = ROOT / "src" / "device" / "handhelds.h"
ID = re.compile(r"^[a-z][a-z0-9]*$")
HOST = "desktop"


def read(path=LIST):
    """(ids, errors): the ids in order, and what is wrong with the file"""
    out, errors = [], []
    for n, line in enumerate(path.read_text().splitlines(), 1):
        word = line.split("#", 1)[0].strip()
        if not word:
            continue
        if not ID.match(word):
            errors.append(f"{path.relative_to(ROOT)}:{n}: '{word}' is not one id (lower case letters and digits)")
        elif word in out:
            errors.append(f"{path.relative_to(ROOT)}:{n}: {word} twice")
        else:
            out.append(word)
    if not out:
        errors.append(f"{path.relative_to(ROOT)}: no handheld")
    return out, errors


def ids():
    """The handhelds in the tree, in config/handhelds' order"""
    out, errors = read()
    if errors:
        raise SystemExit("\n".join(errors))
    return out


PANEL = re.compile(r"\.panel_w\s*=\s*(\d+),\s*\.panel_h\s*=\s*(\d+),\s*\.turn\s*=\s*(\d+)")


def panel(dev):
    """(w, h): a handheld's panel as the launcher reads it, its profile's
    .panel_w and .panel_h turned by its .turn (dmode_surface, Diatom's
    surface and desk mode's window too); None when its profile does not say
    them in that order"""
    path = ROOT / "src" / "device" / f"{dev}_profile.c"
    m = PANEL.search(path.read_text(encoding="utf-8")) if path.exists() else None
    if not m:
        return None
    w, h, turn = (int(g) for g in m.groups())
    return (h, w) if turn % 180 else (w, h)


def header(names):
    return (
        "/* SPDX-License-Identifier: GPL-3.0-only */\n"
        "/* The handhelds in the tree, in config/handhelds' order: written from it\n"
        " * by tools/handhelds.py (make device-files). Do not edit; change\n"
        " * config/handhelds and write it again (make check-devicegen holds it).\n"
        " *\n"
        " * ZY_HANDHELDS(X) calls X(id) once a handheld, so a list of every one is\n"
        " * made from the one list: src/profile.c's linked profiles, profile.h's\n"
        " * and build.h's externs, tools/devicegen.c's builds. A device build\n"
        " * still links its own profile alone (src/profile.c). */\n"
        "#ifndef ZYPEROS_DEVICE_HANDHELDS_H\n"
        "#define ZYPEROS_DEVICE_HANDHELDS_H\n"
        "\n"
        "#define ZY_HANDHELDS(X) " + " ".join(f"X({d})" for d in names) + "\n"
        "\n"
        "#endif\n"
    )


def check():
    bad = []
    names, errors = read()
    bad += errors
    dev = ROOT / "src" / "device"
    for d in names:
        for need in (dev / f"{d}_profile.c", dev / f"{d}_build.c", ROOT / "sd" / d,
                     ROOT / "config" / "device" / f"{d}.mk", ROOT / "config" / "device" / f"{d}.system"):
            if not need.exists():
                bad.append(f"{d}: no {need.relative_to(ROOT)} (docs/porting.md says what each one is)")
    for pattern, suffix in (("*_profile.c", "_profile.c"), ("*_build.c", "_build.c")):
        for p in sorted(dev.glob(pattern)):
            d = p.name[: -len(suffix)]
            if d != HOST and d not in names:
                bad.append(f"{p.relative_to(ROOT)}: {d} is not in config/handhelds")
    for p in sorted((ROOT / "config" / "device").glob("*")):
        if p.stem not in names:
            bad.append(f"{p.relative_to(ROOT)}: {p.stem} is not in config/handhelds")
    released, errors = read(ROOT / "config" / "devices")
    bad += errors
    for d in released:
        if d not in names:
            bad.append(f"config/devices: {d} is released but not in config/handhelds")
    if not HEADER.exists() or HEADER.read_text() != header(names):
        bad.append(f"{HEADER.relative_to(ROOT)} is not what config/handhelds says (make device-files)")
    for line in bad:
        print(f"  FAIL {line}")
    if bad:
        return 1
    print(f"ok: config/handhelds lists {len(names)} handhelds ({', '.join(names)}), each with its profile, "
          "build, card folder and config/device files, and src/device/handhelds.h is what it says")
    return 0


def main(argv):
    what = argv[1] if len(argv) > 1 else "list"
    if what == "list":
        print("\n".join(ids()))
        return 0
    if what == "header":
        sys.stdout.write(header(ids()))
        return 0
    if what == "check":
        return check()
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
