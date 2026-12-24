"""tour.py: plays the FM-1 for a listener, the Mac's voice naming each sound. ARG: a wav to sample (44.1 kHz). Saves nothing; opens the saved beat at the end."""
import subprocess, sys, time
WAV = sys.argv[1]; sys.argv = ["x"]; sys.path.insert(0, __file__.rsplit("/", 1)[0])
import hardware as h
u = h.Unit(); W = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]
def tell(t): print(time.strftime("%H:%M:%S"), t, flush=True); subprocess.run(["say", "-r", "185", t])
def knob(e, d, n=1):
    for _ in range(n): u.cc(e << 4 | 8 + d, 105); time.sleep(.03)
def hold(k, s): u.cc(k, 104); time.sleep(s); u.cc(64 + k, 104); time.sleep(.12)
def key(want):
    while (v := u.project()[9]) != want: knob(5, max(-7, min(7, want - v)))
playing = lambda: u.report()["play"] & 1
if playing(): u.btn("PLAY"); time.sleep(.3)
if u.report()["play"] >> 16 & 1: u.btn("REC"); time.sleep(.1); playing() and u.btn("PLAY")
r = u.report(); assert not r["mode"] and not r["play"] & 1, r; late = r["late"]
part_of = lambda a, n: list(u.project()[a:a + n]); FX, MACH, DIRT = (1352, 4), (1356, 4), (1317, 4)
def on(where, want, what):
    v = part_of(*where); print("  ", what, v, flush=True)
    assert want(v) and playing(), (what, v, playing())
def lots(i): return lambda v: v[i] >= 60 and sum(v) == v[i]
try:
    u.btn("HOME"); u.btn("GLO"); u.btn("GLO"); knob(3, 1); knob(3, 1); u.key(W[2], 1.3); time.sleep(.3)  # the SLOW starter: it has chords
    assert u.project()[1] == 72, u.project()[1]
    sd, dev = h.output(); x = h.np.frombuffer(subprocess.run(["ffmpeg", "-v", "error", "-i", WAV, "-ac", "2", "-ar", "44100", "-f", "f32le", "-"], capture_output=True).stdout, "<f4").reshape(-1, 2)
    tell("Second run. The first one was wrong. I'm sampling a beat first."); u.cc(1); time.sleep(.5); sd.play(x[:44100 * 13], 44100, device=dev, blocking=True); u.until_ready()
    end = time.monotonic() + 60
    while h.np.frombuffer(u.blocks(0x1B, 1, 60), "<u4")[1] >> 16 & 255: assert time.monotonic() < end; time.sleep(.2)
    print("   sampled", u.report()["samples"], "tempo", u.project()[1], flush=True); assert u.report()["samples"] > 100000
    u.btn("HOME"); u.btn("FX"); u.btn("FX"); u.btn("FX"); [knob(e, -7, 9) for e in (2, 3, 4, 5)]
    for _ in range(4): knob(1, -1, 4); u.btn("SEL")
    assert not any(part_of(*FX) + part_of(*MACH)), "effects not off"
    tell("Now a beat, with no effects."); u.btn("PLAY"); time.sleep(6)
    for e, n in ((2, "Tube."), (3, "Mod."), (4, "Space."), (5, "Pump.")):
        tell(n); knob(e, 7, 5); on(FX, lots(e - 2), n); time.sleep(5.5); knob(e, -7, 9); time.sleep(.8)
    for m, n in enumerate(("Machine. Sixty.", "Thirty K, dark.", "Thirty K, bright."), 1):
        tell(n)
        for _ in range(4): knob(1, 1); u.btn("SEL")
        on(MACH, lambda v: v == [m] * 4, n); time.sleep(5.5)
    for _ in range(4): knob(1, -1, 4); u.btn("SEL")
    u.btn("HOME"); u.btn("EDIT"); u.btn("SEQ")  # some chops in the bar, for the dirt
    for i in (0, 3, 6, 10, 12): u.key(W[i]); knob(1, 1)
    u.btn("FX"); [knob(e, -7, 9) for e in (2, 3, 4, 5)]
    on((543, 64), lambda v: sum(x > 0 for x in v) == 5, "chops")
    tell("The sample joins in, clean."); time.sleep(5)
    for e, n in ((2, "Grit."), (3, "Wobble."), (4, "Vinyl."), (5, "Echo.")):
        tell(n); knob(e, 7, 5); on(DIRT, lots(e - 2), n); time.sleep(5); knob(e, -7, 9); time.sleep(.5)
    for k, n in ((20, "Repeat."), (22, "Filter."), (25, "Tape stop.")): tell(n); hold(k, 2); time.sleep(1.2)
    u.btn("FX"); tell("Scratching, over the beat.")
    for m in (0, 4, 5, 6, 8, 11): hold(W[m], 1.9)
    r = u.report(); print("   late blocks", r["late"] - late, "worst", r["now_max_us"], "us of 5803", flush=True)
    u.btn("PLAY"); time.sleep(.6); tell("Stopped. Listen for any hiss."); time.sleep(6)
finally:
    if playing(): u.btn("PLAY"); time.sleep(.4)
    u.until_ready(); u.cc(4); r = u.until_ready(); print("opened", r["seq"], "unsaved", r["play"] >> 24)
tell("That's the end. Your own beat is open again."); u.up.midi.close()
