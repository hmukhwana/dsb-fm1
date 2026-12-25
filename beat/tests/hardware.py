#!/usr/bin/env python3
"""Drive DSB FM on a real FM-1 over USB and check what it did.

  hardware.py selftest             check the sound comparison itself, no FM-1
  hardware.py dump OUT.bin         copy the unit's whole 1 MiB flash (read only), twice, and compare
  hardware.py record               test 1: play a known sound in, read the take back, compare
  hardware.py soak                 test 2: ten minutes with sound coming in (needs a take)
  hardware.py save                 test 3: save, load, and five restarts in the middle of a save
  hardware.py beat                 make a beat with the panel, save, restart, compare; then a clean new beat, saved
  hardware.py sync                 send it a MIDI clock at 88 and 120 BPM, a minute each: do its steps stay on the ticks. Saves nothing
  hardware.py restore DUMP.bin     put the sample store back as it was in a dump, and check it
"""
import json, pathlib, subprocess, sys, time
import numpy as np
R = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(R / "base/tools"))
import flash as f
RATE, LO, HI = 44100, 0x97000, 0xE0000
IDENT = "FM-1_187"
MODE = ["ready", "waiting for sound", "recording", "recorded", "soak", "saving", "loading"]
RES = ["-", "PASS", "FAIL", "PASS, no USB sound"]

class Unit:
    def __init__(self):
        self.open()
    def open(self, wait=20):
        end = time.monotonic() + wait
        while True:
            self.up = f.Updater(["DSB FM"], 0)
            d = self.up.find()
            if d: break
            if time.monotonic() > end: raise SystemExit("no FM-1 answers over USB")
            self.up.sleep(1)
        self.link, ident, _ = d
        if not ident[0].startswith(IDENT): raise SystemExit(f"the FM-1 runs {ident[0]}, not DSB FM ({IDENT}x)")
        self.cc(88, 119); self.cc(97, 119); time.sleep(.1)
    def ask(self, cmd, body, tries=5):
        for _ in range(tries):
            self.link.drain(); self.link.send(f.frame(cmd, body)); end = time.monotonic() + 0.6
            while time.monotonic() < end:
                p = self.link.read(end - time.monotonic()); d = p and f.unpack7(p[1:-1])
                if d and len(d) >= 39 and d[2] == cmd and ~sum(d[6:38]) & 255 == d[38]: return bytes(d[6:38])
        raise SystemExit(f"no answer to {cmd:#x}")
    def blocks(self, cmd, n, base=0):
        return b"".join(self.ask(cmd, (base + k).to_bytes(2, "little")) for k in range(n))
    def report(self):
        w = np.frombuffer(self.blocks(0x1B, 5), "<u4").tolist()
        names = ("magic mode samples rec_gaps soak_ms soak save load blocks sum_us max_us late underruns overruns usb_blocks short "
                 "erase_max_us save_ms load_ms slot seq crc now_max_us play").split()
        r = dict(zip(names, w)); r["chops"] = w[24:40]
        assert r["magic"] == 0x32425344; return r
    def cc(self, v, c=102): self.link.send(bytes([0xBF, c, v]))
    def btn(self, b): self.cc("OCT_DOWN OCT_UP FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC".split().index(b), 103); time.sleep(.05)
    def key(self, k, hold=.05): self.cc(k, 104); time.sleep(hold); self.cc(64 + k, 104); time.sleep(.05)
    def project(self): return self.blocks(0x1B, 48, 5)
    def until_ready(self, s=30):
        end = time.monotonic() + s; time.sleep(.3)
        while (r := self.report())["mode"]:
            if time.monotonic() > end: raise SystemExit(f"stuck: {MODE[r['mode']]}")
            time.sleep(.2)
        return r
    def take(self): return self.blocks(0x1C, 1034 * 132 // 32 + 1)[:1034 * 132]

def decode(take, n):  # IMA ADPCM, blocks of 256
    src = (R / "tests/lib.mjs").read_text(); T = json.loads(src[src.index("const T = ") + 10:src.index("];", src.index("const T = ")) + 1])
    out, p, i = np.empty(n), 0, 0
    for k in range(n):
        b, q = k // 256 * 132, k % 256
        if not q: p, i = int.from_bytes(take[b:b + 2], "little", signed=True), take[b + 2]
        c = take[b + 4 + q // 2] >> (4 if q & 1 else 0) & 15; s = T[i]
        d = (s >> 3) + (s if c & 4 else 0) + (s >> 1 if c & 2 else 0) + (s >> 2 if c & 1 else 0)
        p = max(-32768, min(32767, p - d if c & 8 else p + d)); i = max(0, min(88, i + (-1, -1, -1, -1, 2, 4, 6, 8)[c & 7])); out[k] = p
    return out

HIT = 33000
def beat(seconds=13):  # hits every 0.75 s; each its own pitches, so a slip in time shows
    f_, t = np.arange(int(seconds * RATE)), None
    t, n = f_ % HIT, f_ // HIT; w = 2 * np.pi * (110 + 60 * n) / RATE
    return .65 * np.exp(-t / 14000) * (np.sin(w * t) * .6 + np.sin(w * 3.1 * t) * .25 + np.sin(w * 7.3 * t) * .15)

def compare(y, ref):
    """windows of 46 ms. The start is the place where the most windows agree (one alone can lock onto the wrong cycle of a
    tone); from there each window may move 6 frames from the last: clock drift passes, lost or doubled sound does not"""
    from numpy.fft import rfft, irfft
    ref = np.r_[np.zeros(4000), ref, np.zeros(4000)]; n = len(ref) // 2 * 2; ref = ref[:n]
    up = irfft(np.pad(rfft(ref), (0, n * 4 + 1 - (n // 2 + 1))), n * 8) * 8
    W, step = 1024, 44100 / 22058.8 * 8; idx = np.arange(W) * step
    wins = [a for a in range(0, len(y) - W, W) if np.abs(y[a:a + W]).max() >= 400]
    def fit(a, L):
        j = (a * step + 32000 + L + idx).astype(int)
        if j[0] < 0 or j[-1] >= len(up): return -99.
        s, x = y[a:a + W], up[j]; g = (x @ s) / (x @ x + 1e-9); e = s - g * x
        return 10 * np.log10((s @ s) / (e @ e + 1e-9)) if g > 0 else -99.
    probe = wins[1:12]; lag = max(range(-12000, 12001, 8), key=lambda L: sum(fit(a, L) for a in probe))
    rows = []
    for a in wins:
        db, new = max((fit(a, lag + d), lag + d) for d in range(-48, 49)); rows.append((db, abs(new - lag) / 8 if rows else 0., new / 8)); lag = new
    r = np.array(rows)
    return dict(windows=len(r), median_db=round(float(np.median(r[:, 0])), 1), worst_db=round(float(r[:, 0].min()), 1),
                biggest_slip_frames=float(r[:, 1].max()), drift_frames=float(r[-1, 2] - r[0, 2]))

def output():
    import sounddevice as sd
    sd._terminate(); sd._initialize()
    for i, d in enumerate(sd.query_devices()):
        if d["max_output_channels"] >= 2 and any(n in d["name"] for n in ("Felucca", "DSB FM", "FM-1")): return sd, i
    raise SystemExit("the FM-1 is not among the Mac's sound outputs: " + ", ".join(d["name"] for d in sd.query_devices()))

def main():
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    if what == "selftest":
        ref = beat(); at = 700 + np.arange(200000) * 44100 / 22058.8; y = np.interp(at, np.arange(len(ref)), ref) * 9000
        good = compare(y, ref); assert good["worst_db"] > 20 and good["biggest_slip_frames"] < 1, good
        bad = compare(np.delete(y, slice(100000, 100020)), ref); assert bad["biggest_slip_frames"] > 3 or bad["worst_db"] < 12, bad
        one = compare(np.delete(y, slice(100000, 100004)), ref); assert one["biggest_slip_frames"] > 3 or one["worst_db"] < 12, one
        print("PASS selftest: clean", good, "| 20 samples lost", bad); return
    u = Unit()
    if what == "dump":
        a = u.blocks(0x1A, 32768)
        assert all(a[k:k + 4096] == u.blocks(0x1A, 128, k // 32) for k in range(LO, HI, 0x8000)), "two reads differ"
        pathlib.Path(sys.argv[2]).write_bytes(a); print("read 1 MiB,", sys.argv[2])
    elif what == "restore":
        want = pathlib.Path(sys.argv[2]).read_bytes(); assert len(want) == 1 << 20
        for k in range((HI - LO) // 256):
            r = u.ask(0x1D, k.to_bytes(2, "little") + want[LO + k * 256:LO + k * 256 + 256])
            if r[2] or r[:2] != k.to_bytes(2, "little"): raise SystemExit(f"page {k} was not written: run restore again")
        assert u.blocks(0x1A, (HI - LO) // 32, LO // 32) == want[LO:HI], "it does not read back the same"
        u.cc(4); r = u.until_ready()  # writing mutes it (test_idle): open the saved beat again, as a power-on would
        u.btn("PLAY"); time.sleep(.4); on = u.report()["play"] & 1; u.btn("PLAY"); assert on, "it does not play after the restore"
        print("PASS restore: the sample store is byte for byte as it was, and it plays")
    elif what == "record":
        r = u.report(); assert not r["mode"], MODE[r["mode"]]
        sd, dev = output(); ref = beat(); u.cc(1); time.sleep(.5)
        sd.play(np.repeat(np.r_[np.zeros(RATE // 2), ref][:, None], 2, 1).astype("float32"), RATE, device=dev, blocking=True)
        t0 = time.monotonic(); r = u.until_ready(); slow = 0
        while True:  # it listens for the key: how long, and does the unit still answer promptly
            q = time.monotonic(); w = np.frombuffer(u.blocks(0x1B, 1, 60), "<u4"); slow = max(slow, time.monotonic() - q)
            if not w[1] >> 16 & 255: break
            assert time.monotonic() - t0 < 60, "listens for ever"
        print(f"listened {time.monotonic() - t0:.1f} s, slowest answer {slow * 1000:.0f} ms, late blocks {r['late']}")
        t = u.take(); (R / "runs/record.take").write_bytes(t); y = decode(t, r["samples"]); c = compare(y, ref)
        near = max(abs((x * 2 + HIT / 2) % HIT - HIT / 2) for x in r["chops"]) / 44.1
        ok = r["rec_gaps"] == 0 and r["samples"] == 264704 and c["worst_db"] > 12 and c["biggest_slip_frames"] < 3
        print("PASS" if ok else "FAIL", "record:", c, "gaps", r["rec_gaps"], f"samples {r['samples']}, chops within {near:.1f} ms of a hit")
    elif what == "soak":
        sd, dev = output(); s = (beat(12) * .3).astype("float32"); at = 0
        def fill(out, n, *_):
            nonlocal at; k = (at + np.arange(n)) % len(s); out[:] = s[k][:, None]; at += n
        with sd.OutputStream(RATE, device=dev, channels=2, callback=fill):
            time.sleep(2); u.cc(2); time.sleep(1); t = time.monotonic()
            while (r := u.report())["mode"] == 4 and time.monotonic() - t < 630:
                print(f"{r['soak_ms'] // 1000:4d} s  load {r['sum_us'] / max(1, r['blocks']) / 58.03:5.1f} %  worst {r['max_us']} us  late {r['late']}  usb under {r['underruns']} over {r['overruns']}  short {r['short']}", flush=True); time.sleep(20)
        r = u.report(); print(RES[r["soak"]], "soak:", {k: r[k] for k in "soak_ms blocks max_us late underruns overruns usb_blocks short".split()}, f"average load {r['sum_us'] / r['blocks'] / 58.03:.1f} %")
    elif what == "save":
        r = u.report(); assert r["samples"], "record first"; a = u.take()
        u.cc(3); r = u.until_ready(); print("save", RES[r["save"]], f"{r['save_ms']} ms, slowest erase {r['erase_max_us']} us, seq {r['seq']}")
        u.cc(4); r = u.until_ready(); seq = r["seq"]; same = u.take() == a; print("load", RES[r["load"]], f"{r['load_ms']} ms, same take: {same}")
        ok = same and r["save"] == r["load"] == 1
        for cut in (1, 2, 17, 34, 69, 70):  # after the header's erase, early, middle, late, before patterns B to D, just before the header
            u.cc(31 + cut); u.up.midi.close(); time.sleep(4); u.open(); r = u.until_ready()
            good = r["save"] == 0 and r["load"] == 1 and r["seq"] == seq and u.take() == a; ok &= good; print(f"restart before step {cut}: {'the saved take is whole' if good else 'DAMAGED or lost'} (seq {r['seq']})", flush=True)
        print("PASS save" if ok else "FAIL save")
    elif what == "beat":
        white = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]; r = u.report(); assert r["samples"] and not r["mode"], "record first"
        u.btn("EDIT"); u.btn("SEQ")
        before = u.project(); u.key(white[1]); u.key(white[9]); u.btn("ARP"); u.btn("PLAY"); time.sleep(1); u.btn("REC"); time.sleep(.5); u.key(white[2], .6); time.sleep(3)
        steps = {(time.sleep(.13), u.report()["play"] >> 8 & 255)[1] for _ in range(24)}; u.btn("REC"); worst = u.report()["now_max_us"]; u.btn("PLAY"); time.sleep(.2); r = u.report(); p = u.project(); ok = p != before and len(steps) > 4 and not r["play"] & 1
        print("changed", sum(a != b for a, b in zip(p, before)), "bytes; steps seen", sorted(steps), "worst block", worst, "us")
        u.btn("SAVE"); r = u.until_ready(); ok &= r["save"] == 1 and u.project() == p; print("save", RES[r["save"]], r["save_ms"], "ms")
        u.cc(3); r = u.until_ready(); u.cc(31 + 1); u.up.midi.close(); time.sleep(4); u.open(); r = u.until_ready()  # restarts at the start of a further save
        same = u.project() == p; ok &= same and r["load"] == 1; print("after a restart the beat is", "the same" if same else "DIFFERENT")
        u.btn("GLO"); u.btn("GLO"); u.key(white[2], 1.3); r = u.report(); ok &= r["samples"] == 0; u.btn("SAVE"); r = u.until_ready(); ok &= r["save"] == 1; u.btn("HOME")
        print("PASS beat" if ok else "FAIL beat", "- a clean new beat is saved")
    elif what == "song":  # copy A to B, a song of both, undo: nothing saved. Reopen the saved beat after
        white = [0, 2, 4, 6, 7, 9, 11, 12, 14]; st = lambda: np.frombuffer(u.blocks(0x1B, 1, 60), "<u4").tolist()
        knob = lambda e, d: (u.cc(e << 4 | 8 + d, 105), time.sleep(.05)); assert not u.report()["mode"]
        u.btn("GLO"); u.btn("GLO"); u.key(white[4], 1.3); ok = st()[0] & 255 == 1; a = u.project(); b = u.blocks(0x1B, 34, 64); ok &= a[31:31 + 1088] == b[:1088]
        u.btn("SEQ"); u.key(white[1]); ok &= u.blocks(0x1B, 34, 64) != b; u.btn("GLO"); u.btn("GLO"); knob(4, -1); ok &= u.blocks(0x1B, 34, 64) == b; print("copy and undo", ok)
        u.btn("SEQ"); u.btn("SEQ"); knob(2, 1); u.key(white[1]); knob(2, 1); knob(2, 1); knob(4, 1); knob(5, 1); u.btn("PLAY"); seen = ""; end = time.monotonic() + 40
        while u.report()["play"] & 1 and time.monotonic() < end:
            x = "ABCD"[st()[0] & 255]; seen += x if x != seen[-1:] else ""
        r = u.report(); ok &= seen == "AB" and not r["play"] & 1; print("song played", seen, "and stopped; worst block", r["now_max_us"], "us"); print("PASS song" if ok else "FAIL song")
    elif what == "scratch":  # every move at its fastest and longest over the playing beat: does the interrupt keep up. Nothing saved
        white = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]; r = u.report(); assert r["samples"] and not r["mode"], "record first"
        knob = lambda e, d: (u.cc(e << 4 | 8 + d, 105), time.sleep(.04)); late = r["late"]
        u.btn("FX"); u.btn("FX"); [knob(3, 7) for _ in range(4)]; knob(4, 1); u.btn("PLAY"); time.sleep(3); print("beat alone, worst so far", u.report()["now_max_us"], "us"); worst = {}
        for m, k in enumerate(white):
            u.cc(k, 104); time.sleep(2.5); worst[m] = u.report()["now_max_us"]; u.cc(64 + k, 104); time.sleep(.1)
        u.btn("PLAY"); r = u.report(); ok = max(worst.values()) < 5803 and not r["play"] & 1
        print("worst so far after each move, us:", *worst.values()); print("PASS scratch" if ok else "FAIL scratch")
    elif what == "feel":  # starters, kits, feels, dirt and the hold effects, playing. Makes new beats: nothing saved
        white = [0, 2, 4, 6]; knob = lambda e, d: (u.cc(e << 4 | 8 + d, 105), time.sleep(.05)); assert not u.report()["mode"]; ok = True
        for s in range(4):
            u.btn("GLO"); u.btn("GLO"); s and knob(3, 1); u.key(white[2], 1.3); u.btn("HOME"); p = u.project()
            u.btn("ENV"); [knob(4, 1) for _ in range(s % 3)]; u.btn("LFO"); knob(1, 1); u.btn("FX"); [knob(k, 7) for k in (2, 3, 4, 5) for _ in range(3)]; u.btn("PLAY"); time.sleep(1.5); q = u.project(); steps = set()
            for k in (20, 22, 25): u.cc(k, 104); time.sleep(.7); steps.add(u.report()["play"] >> 8 & 255); u.cc(64 + k, 104); time.sleep(.3)
            steps |= {(time.sleep(.13), u.report()["play"] >> 8 & 255)[1] for _ in range(6)}; u.btn("PLAY"); time.sleep(.3); r = u.report()
            good = p[1] == (88, 92, 72, 98)[s] and p != q and len(steps) > 4 and not r["play"] & 1 and r["now_max_us"] < 5803; ok &= good
            print("starter", s, "bpm", p[1], "steps", sorted(steps), "worst block", r["now_max_us"], "us", "ok" if good else "WRONG", flush=True)
        print("PASS feel" if ok else "FAIL feel")
    elif what == "hsfx":  # each effect and each machine over a playing beat: its cost, and that the knobs land. Makes a new beat: nothing saved
        knob = lambda e, d: (u.cc(e << 4 | 8 + d, 105), time.sleep(.04)); full = lambda e, d: [knob(e, d) for _ in range(9)]; assert not u.report()["mode"]
        u.btn("GLO"); u.btn("GLO"); u.key(4, 1.3); u.btn("HOME"); [u.btn("FX") for _ in range(3)]; [full(e, -7) for e in (2, 3, 4, 5)]
        for _ in range(4): full(1, -1); u.btn("SEL")
        p0 = u.project(); u.btn("PLAY"); time.sleep(2.5); print("dry, worst so far", u.report()["now_max_us"], "us"); late = u.report()["late"]; at = []
        for e, name in ((2, "TUBE"), (3, "MOD"), (4, "SPACE"), (5, "PUMP")): full(e, 7); time.sleep(2.2); print("+", name, "worst so far", u.report()["now_max_us"], "us", flush=True)
        for m in ("60", "30K DK", "30K BR"):
            for _ in range(4): knob(1, 1); u.btn("SEL")
            time.sleep(2.2); at.append(u.report()["now_max_us"]); print("+ all four parts on", m, "worst so far", at[-1], "us", flush=True)
        q = u.project(); diff = [q[i] for i in range(len(q)) if q[i] != p0[i]]; u.btn("PLAY"); time.sleep(.3); r = u.report()
        ok = diff == [100] * 4 + [3] * 4 and r["now_max_us"] < 5803 and r["late"] == late and not r["play"] & 1
        print("knobs landed", diff); print("PASS hsfx" if ok else "FAIL hsfx")
    elif what == "sync":  # the Mac plays the other machine: start, two tempos, stop, continue, then no clock. Changes and saves nothing
        import threading
        lock, send = threading.Lock(), u.link.send
        def safe(b):  # the clock's thread and the questions share one port
            with lock: return send(b)
        u.link.send = safe; r = u.report(); assert not r["mode"], MODE[r["mode"]]; assert not r["play"] & 1, "stop it first"
        p = u.project(); n = p[3] * 16; swing = p[2]; own = p[1]; ticks = []; state = {"bpm": 88, "on": True, "say": 0, "first": 0}; ok = True
        if np.frombuffer(u.blocks(0x1B, 1, 60), "<u4")[0] & 255: raise SystemExit("choose pattern A first")
        if p[1347]: raise SystemExit("turn the song off first")
        def clock():
            t = time.monotonic()
            while state["on"]:
                time.sleep(max(0, t - time.monotonic()))
                if state["say"]: safe(bytes([state["say"]])); state["first"], state["say"] = len(ticks), 0  # just ahead of a tick
                safe(b"\xF8"); ticks.append(time.monotonic()); t += 2.5 / state["bpm"]
        def say(b):
            state["say"] = b
            while state["say"]: time.sleep(.001)
        def row():  # playing, step, when: the answer lies between asking and hearing it
            a = time.monotonic(); w = int(np.frombuffer(u.blocks(0x1B, 1, 2), "<u4")[7]); return w & 1, w >> 8 & 255, a, time.monotonic()
        def follow(seconds, first):  # how many looks find a step that is not one the ticks sent so far allow
            far, seen, end = [], 0, time.monotonic() + seconds
            while time.monotonic() < end:
                on, s, a, b = row(); seen += 1; time.sleep(.007)
                if b - a > .03: continue  # too slow an answer says little
                late = .02; lo, hi = [np.searchsorted(ticks, x) - 1 - first for x in (a - late, b + .003)]  # the ticks out by then; the sound is up to two blocks and a read behind
                if lo < 0: continue
                may = {(k // 12 * 2 + (k % 12 >= c)) % n for k in range(lo, hi + 1) for c in (12 * swing // 100, -(-12 * swing // 100))}  # swing falls between two ticks
                far.append(0 if on and s in may else 1)
            return sum(far), len(far), seen
        th = threading.Thread(target=clock, daemon=True); th.start(); time.sleep(1.5)
        for bpm in (88, 120):
            state["bpm"] = bpm; time.sleep(2); say(0xFA); time.sleep(1); bad, of, seen = follow(60, state["first"])
            good = of > 500 and bad <= of // 100; ok &= good; print(f"{bpm} BPM: {of} of {seen} looks used, {bad} off the ticks", "ok" if good else "WRONG", flush=True)
        say(0xFC); time.sleep(.3); on, s, *_ = row(); time.sleep(1); good = not on and row()[1] == s; ok &= good; print("stop at step", s, "ok" if good else "WRONG")
        say(0xFB); time.sleep(.25); on, t, *_ = row(); good = on and 0 < (t - s) % n <= 4; ok &= bool(good); print("continue at step", t, "ok" if good else "WRONG")
        state["on"] = False; th.join(); time.sleep(1.6); t0, s0 = time.monotonic(), row()[1]; count, last = 0, s0  # its own tempo again
        while time.monotonic() - t0 < 10: s = row()[1]; count += (s - last) % n; last = s
        want = 10 * own / 15; good = abs(count - want) < 2; ok &= good; print(f"no clock: {count} steps in 10 s, {want:.1f} at its own {own} BPM", "ok" if good else "WRONG")
        safe(b"\xFC"); time.sleep(.3); r = u.report(); ok &= not r["play"] & 1 and u.project() == p and r["now_max_us"] < 5803; print("worst block", r["now_max_us"], "us; the beat is", "as it was" if u.project() == p else "CHANGED"); print("PASS sync" if ok else "FAIL sync")
    else: raise SystemExit(__doc__)
    u.up.midi.close()
if __name__ == "__main__": main()
