"""hands.py [rehearse]: watches a person press every key, button and knob. Phase 1: all 27 keys, each recorded as its
own note. Phase 2: the list in WANT, seen as changes in the beat. Prints every change. Leaves a messy beat: restore after."""
import sys, time, threading
rehearse = "rehearse" in sys.argv; sys.argv = ["x"]; sys.path.insert(0, __file__.rsplit("/", 1)[0])
import hardware as h
T0 = time.monotonic()
def say(*a): print(time.strftime("%H:%M:%S"), *a, flush=True)
NAMES = ("ver bpm swing bars level0 level1 level2 level3 mute key chord roll bsound btone bdecay bslide bduck ksound ktone kdecay kattack oct0 oct1 "
         + " ".join(f"pad{i}" for i in range(8))).split()
TAIL = "kit late0 late1 late2 loose grit wobble vinyl echo".split()
WANT = [("HOME + knob 1", "bpm"), ("knob 2", "swing"), ("knob 3", "bars"), ("knob 4", "key"), ("LFO", "late0"), ("FX", "grit"), ("EDIT", "chop"),
        ("ARP", "chord"), ("OCT +", "oct1+"), ("OCT -", "oct1-"), ("ENV", "kdecay"), ("ALGORITHM knob", "ksound"), ("SEL", "kit"),
        ("SELECT knob", "chop bdecay kdecay"), ("GLO", "level0"), ("SEQ", "swing"), ("PRESETS knob", "pattern"), ("PLAY", "playing+"),
        ("PLAY again", "playing-"), ("REC", "rec+"), ("SAVE", "seq+")]
u = h.Unit()
def look():
    a = u.blocks(0x1B, 1, 5); b = u.blocks(0x1B, 8, 5 + 35); r = h.np.frombuffer(u.blocks(0x1B, 1, 2), "<u4"); w = h.np.frombuffer(u.blocks(0x1B, 1, 60), "<u4")
    s = dict(zip(NAMES, a)); s.update(zip(TAIL, b[192:])); s["chop"] = hash(b[:192]); s["oct1"] = (s["oct1"] + 128) % 256
    s.update(playing=int(r[7]) & 1, rec=int(r[7]) >> 16 & 1, seq=int(r[4]), pattern=int(w[0]) >> 8 & 255); return s
def notes(): return {x for x in u.blocks(0x1B, 11, 5 + 24)[799 - 768:799 - 768 + 256] if x}
def knob(e, d): u.cc(e << 4 | d + 8, 105); time.sleep(.03)
def to(name, e, want, step=1):
    for _ in range(140):
        v = look()[name]
        if v == want: return
        knob(e, max(-7, min(7, want - v)) if step else (1 if want > v else -1))
    raise SystemExit(f"could not set {name}")
r = u.report(); assert r["samples"] and not r["mode"] and not r["play"] & 1, "record first, and stop"
u.btn("HOME"); to("bpm", 2, 50); to("bars", 4, 4, 0); to("key", 5, 12)
for i, k in enumerate((1, 3, 5, 8)):  # mute the four parts, so only what is played is heard
    if not look()["mute"] >> i & 1: u.key(k)
assert look()["mute"] == 15, look()["mute"]
to("key", 5, 24); u.btn("ARP"); to("chord", 2, 0, 0); old = notes(); assert not old, old
u.btn("REC"); say("phase 1: press all 27 keys")
seen, n0 = set(), None
def play_keys():
    for k in range(27): u.key(k, .25); fresh()
def fresh():
    new = notes() - seen
    if new: seen.update(new); say("notes", sorted(new), f"{len(seen)} of 27")
if rehearse: play_keys()
end = time.monotonic() + 3000
while len(seen) < 27 and time.monotonic() < end: fresh(); time.sleep(.1)
say("phase 1 done:", len(seen), "different keys, in a row:", max(seen) - min(seen) == 26)
u.btn("PLAY"); time.sleep(.3)
if look()["rec"]: u.btn("REC"); u.btn("PLAY") if look()["playing"] else None
u.btn("HOME"); to("bpm", 2, 90); to("key", 5, 12); to("bars", 4, 2, 0)
for k in (1, 3, 5, 8): u.key(k)
s = look(); assert not s["playing"] and not s["rec"], s
say("phase 2: buttons and knobs"); events = []; t = time.monotonic(); look(); say(f"one look takes {time.monotonic() - t:.2f} s")
def watch():
    global s
    n = look()
    for k in n:
        if n[k] != s[k]: events.append((k, n[k] > s[k])); say("  ", k, s[k] if k != "chop" else "", "->", n[k] if k != "chop" else "changed")
    s = n
def score():
    at, miss = 0, []
    for name, w in WANT:
        up = {"+": True, "-": False}.get(w[-1]); keys = w.rstrip("+-").split()
        hit = next((i for i in range(at, len(events)) if events[i][0] in keys and (up is None or events[i][1] == up)), None)
        if hit is None: miss.append(name)
        else: at = hit + 1
    return miss
if rehearse:
    B, K = u.btn, lambda e, d=2: knob(e, d)
    for step in [lambda: (B("HOME"), K(2)), lambda: K(3), lambda: K(4), lambda: K(5), lambda: (B("LFO"), K(2)), lambda: (B("FX"), K(2)), lambda: (B("EDIT"), K(2, -2)),
                 lambda: (B("ARP"), K(2)), lambda: B("OCT_UP"), lambda: B("OCT_DOWN"), lambda: (B("ENV"), K(3, -2)), lambda: K(1), lambda: (B("SEL"), K(4)),
                 lambda: (K(0, 1), K(3)), lambda: (B("GLO"), K(2, -2)), lambda: (B("SEQ"), K(4)), lambda: K(6, 1), lambda: B("PLAY"), lambda: B("PLAY"), lambda: B("REC"),
                 lambda: B("PLAY"), lambda: B("SAVE")]: step(); time.sleep(.25); watch() if u.report()["mode"] == 0 else (u.until_ready(), watch())
end = time.monotonic() + 3000; last = None
while time.monotonic() < end and score():
    watch(); m = score()
    if m != last: last = m; say("still to see:", ", ".join(m) or "nothing")
    if rehearse: break
    time.sleep(.05)
m = score(); say("not seen: " + ", ".join(m) if m else "PASS hands: every button and knob did its job")
if not m: u.until_ready(); u.cc(4)  # the screen says OPENED
