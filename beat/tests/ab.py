"""ab.py WORDS: the same beat on whatever is installed: clean, 30K Dark, 30K Bright, named by the Mac. Saves nothing; opens the saved beat at the end."""
import subprocess, sys, time
SAY = " ".join(sys.argv[1:]); sys.argv = ["x"]; sys.path.insert(0, __file__.rsplit("/", 1)[0])
import hardware as h
u = h.Unit()
def tell(t): print(t, flush=True); subprocess.run(["say", "-r", "185", t])
def knob(e, d, n=1):
    for _ in range(n): u.cc(e << 4 | 8 + d, 105); time.sleep(.03)
r = u.report(); assert not r["mode"] and not r["play"] & 1 and not r["play"] >> 24, r
print("MASTER knob", h.np.frombuffer(u.blocks(0x1B, 1, 60), "<u4")[2], "of 1023 (0: this version can't tell)")
u.btn("HOME"); u.btn("GLO"); u.btn("GLO"); u.key(4, 1.3); time.sleep(.3); u.btn("HOME"); [u.btn("FX") for _ in range(3)]
def machine(m):
    for _ in range(4): knob(1, -1, 4); knob(1, 1, m); u.btn("SEL")
    got = list(u.project()[1356:1360]); assert got == [m] * 4, got
machine(0); tell(SAY); u.btn("PLAY"); time.sleep(6)
for m, n in ((2, "Thirty K, dark."), (3, "Bright."), (2, "Dark."), (3, "Bright.")): tell(n); machine(m); time.sleep(4.5)
u.btn("PLAY"); time.sleep(.4); u.cc(4); r = u.until_ready(); print("opened", r["seq"], "late", r["late"], "worst", r["now_max_us"]); u.up.midi.close()
