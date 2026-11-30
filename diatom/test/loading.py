"""A game's loading picture end to end (src/loading.h), against the stub core.

  - A load longer than the hold: Diatom asks for the picture (LOADING path=
    w= h= seq= stage=) once the hold is over and before RUNNING, a stand-in
    launcher writes it, and its frames reach the desk's frame file: first
    what the panel showed, then the picture. RUNNING follows the load, and
    the game's frames replace the picture.
  - A load inside the hold asks for nothing, shows nothing, and is no slower
    than one with no picture named at all: the time from RUN to RUNNING
    over a run of each, side by side (the cost a fast start must not pay).
  - A resume: RESUMING over the paused game, its LOADING after the hold
    while the menu has not said RESUME, the picture shown, then RESUME.
  - A picture written for the last request is not shown for this one.

Needs build/desktop (diatom and stubcore.so) and SKIPS without them, as
test/resident.py does. SDL's dummy drivers; the frames go to a desk frame
file (DIATOM_DESKFB), which is how the launcher's desk mode sees them.

    python3 test/loading.py [diatom stubcore.so]
"""
import os, socket, statistics, struct, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = sys.argv[1] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/diatom"
STUB = sys.argv[2] if len(sys.argv) > 2 else f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = tempfile.mkdtemp(prefix="diatom-loading-")
W, H = 640, 480
TO, FROM = 0x203040, 0xD0C0B0
fails = []

def check(name, ok, got=""):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

def picture(path, seq, w, h, with_from=True):
    """A picture as the launcher writes it: `to` and `from` flat, no bar,
    sprite or words (test/loadpic_test.c holds those)"""
    head = b"DTLD" + struct.pack("<HHHIH", 1, w, h, seq, 1 if with_from else 0)
    head += struct.pack("<HHHHIH", 0, 0, 0, 0, 0, 1200)
    head += struct.pack("<HHHHHH", 0, 0, 0, 0, 0, 0) + struct.pack("<H", 0)
    assert len(head) == 44
    body = struct.pack("<I", 0xFF000000 | TO) * (w * h)
    if with_from: body += struct.pack("<I", 0xFF000000 | FROM) * (w * h)
    with open(path + ".tmp", "wb") as f:
        f.write(head + body)
    os.rename(path + ".tmp", path)

class Diatom:
    def __init__(self, tag, **env):
        self.sock, self.fb = f"{TMP}/{tag}.sock", f"{TMP}/{tag}.fb"
        self.err_path = f"{TMP}/{tag}.err"
        self.err = open(self.err_path, "w")
        self.p = subprocess.Popen(
            [BIN, "--socket", self.sock, "--save", TMP, "--system", TMP],
            env=dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                     SDL_AUDIODRIVER="dummy", DIATOM_DESKFB=self.fb,
                     DIATOM_SURFACE=f"{W}x{H}", **env),
            stdout=subprocess.DEVNULL, stderr=self.err)
        end = time.time() + 30
        while not os.path.exists(self.sock) and time.time() < end:
            time.sleep(0.02)
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(self.sock)
        self.buf = b""
        self.lines("READY", 30)

    def send(self, m):
        self.s.sendall((m + "\n").encode())

    def lines(self, until, timeout):
        """Lines, with the time each came, until one starts with `until`"""
        out, end = [], time.time() + timeout
        self.s.settimeout(0.01)
        while time.time() < end:
            while b"\n" in self.buf:
                l, self.buf = self.buf.split(b"\n", 1)
                out.append((time.monotonic(), l.decode().strip()))
                if out[-1][1].startswith(until): return out
            try:
                d = self.s.recv(65536)
            except socket.timeout:
                continue
            if not d: break
            self.buf += d
        return out

    def pixel(self, x=W // 2, y=H // 2):
        """The desk frame's pixel and its frame count"""
        with open(self.fb, "rb") as f:
            head = f.read(64)
            frames = struct.unpack_from("<I", head, 28)[0]
            f.seek(64 + (y * W + x) * 4)
            return struct.unpack("<I", f.read(4))[0] & 0xFFFFFF, frames

    def close(self):
        self.send("QUIT")
        try: self.p.wait(30)
        except subprocess.TimeoutExpired: self.p.kill()
        self.err.close()
        return open(self.err_path, errors="replace").read()

def fields(line):
    return dict(f.split("=", 1) for f in line.split("\t")[1:] if "=" in f)

PIC = f"{TMP}/loading.dtld"
RUN = f"RUN\tcore={STUB}"
LOAD = f"\tloading={PIC}\tloadhold=300\tloadin=100"

# ---- a slow start ----------------------------------------------------------
d = Diatom("slow", STUBCORE_LOAD_MS="1500")
t0 = time.monotonic()
d.send(RUN + LOAD)
got = d.lines("LOADING", 10)
asked = [l for l in got if l[1].startswith("LOADING")]
check("a load past the hold asks for its picture", bool(asked), got)
if asked:
    t, line = asked[0]
    f = fields(line)
    check("...after the hold (300 ms), not before", t - t0 >= 0.29, f"{(t - t0) * 1000:.0f} ms")
    check("...at the surface's size, for its file",
          f.get("w") == str(W) and f.get("h") == str(H) and f.get("path") == PIC, f)
    check("...and says the load's stage", f.get("stage") == "load", f)
    picture(PIC, int(f["seq"]), W, H)
    # the first frames come in from `from`; by the load-in's end, `to`
    seen, end = set(), time.time() + 1.0
    while time.time() < end:
        seen.add(d.pixel()[0])
        time.sleep(0.005)
    check("its frames reach the panel: from what it showed to the picture",
          FROM in seen or any(c not in (TO, 0) for c in seen), sorted(hex(c) for c in seen)[:6])
    check("...and end on the picture", d.pixel()[0] == TO, hex(d.pixel()[0]))
    got = d.lines("RUNNING", 10)
    check("RUNNING follows the load", any(l[1].startswith("RUNNING") for l in got), got)
    time.sleep(0.3)
    check("the game's frames replace the picture", d.pixel()[0] != TO, hex(d.pixel()[0]))
d.send("STOP")
d.lines("EXIT", 10)
log = d.close()
check("Diatom says the picture came and what it cost",
      "its picture came" in log and "of CPU" in log,
      [l for l in log.splitlines() if "loading" in l])

# ---- a fast start: nothing asked, no slower --------------------------------
def start_ms(d, extra):
    t0 = time.monotonic()
    d.send(RUN + extra)
    got = d.lines("RUNNING", 10)
    t1 = [t for t, l in got if l.startswith("RUNNING")]
    d.send("STOP")
    d.lines("EXIT", 10)
    return (t1[0] - t0) * 1000 if t1 else None, got

d = Diatom("fast")
start_ms(d, "")                      # the core opened once, for both
with_pic, without = [], []
asked_any = False
for i in range(20):
    ms, got = start_ms(d, LOAD)
    with_pic.append(ms)
    asked_any |= any(l.startswith("LOADING") for _, l in got)
    ms, got = start_ms(d, "")
    without.append(ms)
log = d.close()
check("a load inside the hold asks for nothing", not asked_any)
mw, mo = statistics.median(with_pic), statistics.median(without)
print(f"         RUN to RUNNING, median of 20: {mw:.2f} ms with a picture named, "
      f"{mo:.2f} ms without")
check("...and is no slower than one with no picture named (within 2 ms)", mw <= mo + 2.0,
      f"{mw:.2f} against {mo:.2f}")

# ---- a resume ---------------------------------------------------------------
d = Diatom("resume")
d.send(RUN)
d.lines("RUNNING", 10)
time.sleep(0.2)
d.send("PAUSE")
d.lines("PAUSED", 10)
t0 = time.monotonic()
d.send("RESUMING" + LOAD)
got = d.lines("LOADING", 5)
asked = [l for l in got if l[1].startswith("LOADING")]
check("a resume still going at the hold asks for its picture", bool(asked), got)
if asked:
    t, line = asked[0]
    f = fields(line)
    check("...after the hold", t - t0 >= 0.29, f"{(t - t0) * 1000:.0f} ms")
    check("...and says it is a resume", f.get("stage") == "resume", f)
    # first a picture for the request before, which is not shown
    picture(PIC, int(f["seq"]) - 1, W, H)
    time.sleep(0.2)
    check("a picture for another request is not shown", d.pixel()[0] != TO, hex(d.pixel()[0]))
    picture(PIC, int(f["seq"]), W, H)
    end = time.time() + 1.0
    while time.time() < end and d.pixel()[0] != TO:
        time.sleep(0.01)
    check("...this one's is", d.pixel()[0] == TO, hex(d.pixel()[0]))
d.send("RESUME")
got = d.lines("RUNNING", 5)
check("RESUME ends it, and the game goes on", any(l[1].startswith("RUNNING") for l in got), got)
time.sleep(0.3)
check("the game's frames replace the picture", d.pixel()[0] != TO, hex(d.pixel()[0]))
d.send("STOP")
d.lines("EXIT", 10)
d.close()

print("loading: " + (f"{len(fails)} failed" if fails else "all passed"))
sys.exit(1 if fails else 0)
