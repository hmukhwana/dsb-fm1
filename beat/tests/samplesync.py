#!/usr/bin/env python3
"""A real MPC Sample's MIDI clock, bridged by the Mac to the FM-1, and how the FM-1 follows it.

  samplesync.py listen [SECONDS]   only count what the Sample sends over USB (touches nothing)
  samplesync.py follow [SECONDS]   pass clock, start, stop and continue on to the FM-1 and watch its steps (saves nothing)
"""
import pathlib, sys, time, threading
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "base" / "tools")); sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import flash, numpy as np

def sample(on_bytes):  # the Sample's USB MIDI source; on_bytes(bytes) for all it sends
    cm = flash.CoreMidi(); cm.pump(.3)
    eps = [(n, e) for n, e in cm.ports() if "mpc" in n.lower()]
    if not eps: raise SystemExit("no MPC Sample MIDI port on USB: " + str([n for n, _ in cm.ports()]))
    link = cm.open(eps[0][1]); link.feed = on_bytes; return cm, eps[0][0]

def main():
    what = sys.argv[1] if len(sys.argv) > 1 else ""; secs = float(sys.argv[2]) if len(sys.argv) > 2 else 20
    n = {0xF8: 0, 0xFA: 0, 0xFB: 0, 0xFC: 0, "other": 0}; ticks = []; out = [None]; lock = threading.Lock()
    def got(data):
        t = time.monotonic()
        for b in data:
            if b in n:
                n[b] += 1
                if b == 0xF8: ticks.append(t)
                if out[0]:
                    with lock: out[0](bytes([b]))
            elif b >= 0x80: n["other"] += 1
    if what == "listen":
        cm, name = sample(got); end = time.monotonic() + secs
        while time.monotonic() < end: cm.pump(.2)
        d = np.diff(ticks); print(name, {hex(k) if isinstance(k, int) else k: v for k, v in n.items()}, f"tempo {2.5 / np.median(d):.2f} BPM, tick spread {1000 * (np.percentile(d, 99) - np.percentile(d, 1)):.2f} ms" if len(d) > 24 else "no clock")
    elif what == "follow":
        import hardware
        u = hardware.Unit(); send = u.link.send
        def safe(b):
            with lock: return send(b)
        u.link.send = lambda b: send(b)  # questions come from this thread; the lock is taken around both below
        r = u.report(); assert not r["mode"], r["mode"]
        cm, name = sample(got); out[0] = send
        rows = []; end = time.monotonic() + secs
        while time.monotonic() < end:
            cm.pump(.004); a = time.monotonic()
            with lock: pass
            w = int(np.frombuffer(u.blocks(0x1B, 1, 2), "<u4")[7]); b = time.monotonic()
            if b - a < .03: rows.append((a, b, w & 1, w >> 8 & 255, len(ticks)))
        out[0] = None; p = u.project(); steps = p[3] * 16
        d = np.diff(ticks); print(name, {hex(k) if isinstance(k, int) else k: v for k, v in n.items()})
        if len(d) < 48: raise SystemExit("FAIL: the Sample sent no clock. Is Clock Out on, and is it playing?")
        print(f"Sample clock: {2.5 / np.median(d):.2f} BPM, tick spread {1000 * (np.percentile(d, 99) - np.percentile(d, 1)):.2f} ms as the Mac saw it")
        play = [x for x in rows if x[2]]; print(f"looks {len(rows)}, playing in {len(play)}")
        if len(play) < 50: raise SystemExit("FAIL: the FM-1 did not play along")
        # the step should advance by 2 every 12 ticks: the count of ticks against the step, modulo the pattern, must stay put
        off = np.array([(x[3] * 6 - x[4]) % (steps * 6) for x in play]); base = np.bincount(off // 6 % steps).argmax()
        slip = np.abs(((off - base * 6 + steps * 3) % (steps * 6)) - steps * 3)
        print(f"step against the Sample's tick count: within {slip.max()} ticks over {play[-1][0] - play[0][0]:.0f} s (a tick is {1000 * np.median(d):.1f} ms; swing and the Mac's two USB hops are inside this)")
        print("PASS samplesync" if slip.max() <= 9 else "FAIL samplesync: it drifted")
    else: print(__doc__)
main()
