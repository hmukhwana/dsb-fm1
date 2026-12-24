#!/usr/bin/env python3
"""Turn the beat saved on an FM-1 with DSB FM into a project HS-DSB opens on the MPC Sample.

  to_sample.py DUMP.bin OUT_DIR [--name "ZZ FM Beat"]   DUMP: the whole 1 MiB flash (tests/hardware.py dump)
                                                        writes OUT_DIR/<name>/: project.json, samples/, NOT-CARRIED.txt
  to_sample.py fm1 OUT_DIR                              the same, read straight off the FM-1 on USB (read only)
  to_sample.py DUMP.bin OUT_DIR --older                 the save before the newest one, while it is still there
  to_sample.py --selftest

The dump is only read. The project holds the take: keep it as private as the dump."""
import argparse, json, math, pathlib, re, struct, sys, wave, zlib
import numpy as np
SRC = pathlib.Path(__file__).resolve().parents[1] / "src"
LO, HI = 0x97000, 0xE0000                       # the store in the flash (tests/hardware.py)
SECTOR, SLOT, BLK_N, BLK_B, TAKE_N = 4096, 36 * 4096, 256, 132, 1034 * 256   # store.c, adpcm.h, dsb.h
FM_RATE, RATE, PPQN = 44117.6, 44100, 960       # the FM-1's real rate (the take runs at half of it); HS-DSB's rate and ticks a beat
A, CHOP, KIT, FX, SIZE, PAT = 31, 1120, 1312, 1352, 1360, 1088   # offsets of a, chop, kit and fx in project_t; its size, and pat_t's
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173,
        190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
        2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
        18500, 20350, 22385, 24623, 27086, 29794, 32767]
MACHINE = ["CLEAN", "60", "30K DK", "30K BR"]

crc = lambda b: zlib.crc32(b) ^ 0xFFFFFFFF       # store.c does not flip the bits at the end
word = lambda b, at: struct.unpack_from("<I", b, at)[0]
take_bytes = lambda n: -(-n // BLK_N) * BLK_B

# ---- the store
def nibble(p, i, c):
    s = STEP[i]; d = (s >> 3) + (s if c & 4 else 0) + (s >> 1 if c & 2 else 0) + (s >> 2 if c & 1 else 0)
    return max(-32768, min(32767, p - d if c & 8 else p + d)), max(0, min(88, i + (-1, -1, -1, -1, 2, 4, 6, 8)[c & 7]))

def decode(take, n):
    out, p, i = np.empty(n), 0, 0
    for k in range(n):
        b, q = k // BLK_N * BLK_B, k % BLK_N
        if not q: p, i = int.from_bytes(take[b:b + 2], "little", signed=True), min(88, take[b + 2])
        p, i = nibble(p, i, take[b + 4 + q // 2] >> (4 if q & 1 else 0) & 15); out[k] = p
    return out

def head(store, slot):
    """the header of a slot as store.c's head_read opens it: (seq, samples, take crc, crc of B to D, project_t) or None"""
    h = store[slot * SLOT:][:SECTOR]; ver = h[16]
    if h[:4] != b"DSB2": return None
    seq, n, tc = struct.unpack_from("<3I", h, 4); p = h[16:16 + SIZE]
    if ver == 1:                                 # saved by 0.2: nothing after the chops, pattern A only
        if crc(h[:16 + KIT]) != word(h, 16 + KIT): return None
        p, mc = p[:KIT] + bytes(16) + bytes([2, 2, 2]) + bytes(SIZE - KIT - 19), 0
    elif ver == 2:                               # 0.3: no fx, no machines
        if crc(h[:20 + FX]) != word(h, 20 + FX): return None
        p, mc = p[:FX] + bytes(SIZE - FX), word(h, 16 + FX)
    elif ver == 3:
        if crc(h[:20 + SIZE]) != word(h, 20 + SIZE): return None
        mc = word(h, 16 + SIZE)
    else: return None
    ok = n <= TAKE_N and p[1] >= 50 and all(1 <= b <= 4 for b in (p[3], *p[1328:1331])) and max(p[1331:1347]) <= 32 and p[1349] < 16 and p[1350] <= 200 and p[1351] <= 2 and max(p[FX:FX + 4]) <= 100 and max(p[1356:]) < 4
    return (seq, n, tc, mc, p) if ok else None

def body(store, slot, h):
    """the take and patterns B to D, or None if either is damaged"""
    seq, n, tc, mc, p = h; at = slot * SLOT; take = store[at + SECTOR:][:take_bytes(n)]; more = store[at + SLOT - SECTOR:][:3 * PAT]
    return None if crc(take) != tc or (mc and crc(more) != mc) else (take, more if mc else bytes(3 * PAT))

def newest(store, older=False):
    """the slot the FM-1 itself would open: the newest good one, or the other if its sound is damaged"""
    good = sorted(((h, s) for s in (0, 1) if (h := head(store, s))), key=lambda x: (-x[0][0], x[1]))
    if not good: raise SystemExit("No good saved beat in this dump: neither slot has a DSB FM header with a right checksum.")
    if older and len(good) < 2: raise SystemExit("There is no older save in this dump.")
    for h, s in good[1:] if older else good:
        if b := body(store, s, h): break
        print(f"Save {h[0]} is damaged (bad checksum).", file=sys.stderr)
    else: raise SystemExit("No good saved beat in this dump: the checksum of the sound or the patterns is wrong.")
    if not h[1]:
        o = next((x for x, t in good if t != s and x[1] and body(store, t, x)), None)
        raise SystemExit(f"Save {h[0]} has an empty take: there is no sample to carry." +
                         (f" The older save {o[0]} has a take of {o[1] * 2 / FM_RATE:.1f} s: add --older to use it." if o and not older else ""))
    return s, h, *b

# ---- the maths
def tick(step, swing): return step // 2 * PPQN // 2 + (step & 1) * round(PPQN / 2 * swing / 100)   # as engine.c's step_on: a pair is an eighth
def frame(n): return round(n * 2 * RATE / FM_RATE)                          # a place in the take -> the same place in our WAV
def tenths(g): return max(-600, min(60, round(200 * math.log10(g)))) if g > 0 else -600
def velocity(v): return max(1, min(127, round(127 * math.sqrt(v / 127))))   # the FM-1's level follows velocity, HS-DSB's its square

def resample(x, n):                              # x -> n samples of the same length in time, sharp up to the old rate's top
    pad = 256; y = np.r_[x, np.zeros(pad)]; m = round(len(y) * n / len(x)); f = np.fft.rfft(y)
    f = np.pad(f, (0, max(0, m // 2 + 1 - len(f))))[:m // 2 + 1]
    return np.fft.irfft(f, m)[:n] * m / len(y)

def save_wav(path, x):
    v = np.clip(np.round(x * 256), -2**23, 2**23 - 1).astype("<i4")         # 24 bits, mono; x is in 16-bit steps
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1); w.setsampwidth(3); w.setframerate(RATE); w.writeframes(v.view(np.uint8).reshape(-1, 4)[:, :3].tobytes())

def kits():
    t = (SRC / "kit.h").read_text(); pcm = {k: np.array(v.split(","), float) for k, v in re.findall(r"(KIT_\d_\d)\[\d+\] = \{([^}]*)\}", t)}
    step = re.findall(r"\{(KIT_\d_\d),\d+u?,(\d)\}", t); q = [re.findall(r'"([^"]+)"', x) for x in re.findall(r"KIT_(?:NAME|TITLE)\[.*", t)]
    assert len(pcm) == len(step) == len(q[0]) == 8 * len(q[1]), "kit.h has changed shape"
    return [(q[1][k], [(q[0][k * 8 + i], pcm[n], int(s)) for i, (n, s) in enumerate(step[k * 8:k * 8 + 8])]) for k in range(len(q[1]))]

# ---- the project
def convert(store, name, older=False):
    slot, (seq, n, _, _, p), take, more = newest(store, older)
    bpm, swing, level, mute = p[1], p[2], p[4:8], p[8]; bars = [p[3], *p[1328:1331]]; pats = [p[A:A + PAT], *(more[i * PAT:][:PAT] for i in range(3))]
    # pat_t: drum[8][64] cut[64] cut_vel[64] bass[64] bass_len[64] keys[64][4] keys_len[64]
    kit, sounds = kits()[p[KIT] if p[KIT] < 3 else 0]
    total = frame(n) // 2 * 2                    # even: a 24-bit mono WAV then needs no pad byte
    wavs = {"samples/s000-FM Take.wav": resample(decode(take, n), total)}
    pp = lambda a, b, lev, semi, group: dict(start=a, end=b, loop=a, level=lev, velsens=127, semi=semi, mutegrp=group, cutoff=127, fdepth=64, oneshot=1)
    chops, drums, silent = [], [], []
    for i in range(16):
        a, b, semi, lev = struct.unpack_from("<IIbB", p, CHOP + 12 * i); b = min(b, n)
        if a >= b: silent.append(i + 1); continue
        chops.append(dict(id=i, sample="samples/s000-FM Take.wav", label=f"Chop {i + 1}", track=0, mute=0,
                          pp=pp(frame(a), min(frame(b), total), tenths(127 * lev * 3 / 32768), max(-12, min(12, semi)), 1)))
    for i, (nm, pcm, st) in enumerate(sounds):
        f = f"samples/s{i + 1:03d}-{nm}.wav"; m = round(len(pcm) / st * RATE / FM_RATE) * 2; wavs[f] = resample(pcm, m)
        drums.append(dict(id=i, sample=f, label=nm, track=1, mute=0, pp=pp(0, m, tenths(127 * p[23 + i] * 2 / 32768), 0, 2 if i in (2, 3) else 0)))
    seqs, count = [], []
    for k, (q, nb) in enumerate(zip(pats, bars)):
        c = dict(name="ABCD"[k], chops=0, drums=0, scratches=0, bass=0, keys=0, dead=0, hidden=sum(map(bool, (q[r * 64 + s] for r in range(9) for s in range(nb * 16, 64))))); notes = []
        for s in range(nb * 16):
            at, cut = tick(s, swing), q[512 + s]
            if cut > 16: c["scratches"] += 1
            elif cut in silent: c["dead"] += 1
            elif cut: c["chops"] += 1; notes.append([at, PPQN // 4, 0, cut - 1, velocity(q[576 + s])])
            for i in range(8):
                if q[i * 64 + s]: c["drums"] += 1; notes.append([at, PPQN // 4, 1, i, velocity(q[i * 64 + s])])
            c["bass"] += q[640 + s] > 0; c["keys"] += q[768 + 4 * s] > 0
        seqs.append(dict(id=k, name="FM " + "ABCD"[k], bars=nb, sig=[4, 4], tempo=0, notes=notes)); count.append(c)
    song = []
    for v in p[1331:1347]:
        if not v: break
        song.append([(v - 1) % 4, 1 + (v - 1) // 4])
    strip = lambda i, part: dict(strip=i, level=tenths(level[part] * 340 / 32768), pan=0, mute=mute >> part & 1, solo=0)
    project = dict(format="hs-os-project", version=2, name=name, tempo=bpm * 1000, tempo_global=1, bank=0, pad=0, track=0, seq=0, swing=swing, pool=list(wavs),
                   track_names=["FM Chops", "FM Drums"], pads=chops, sequences=seqs, song=song, mixer=[strip(0, 1), strip(1, 0)],
                   programs=dict(on=1, cur=0, track=[0, 1] + [0] * 14, list=[dict(id=0, name="FM Chops", out=0, volume=0),
                                                                              dict(id=1, name=f"FM {kit} Kit", out=0, volume=0, kfx=[], pads=drums)]))
    per = lambda key: f"{sum(c[key] for c in count)} (" + ", ".join(f"{c['name']} {c[key]}" for c in count) + ")"
    late, dirt, fx, mach = p[1313:1317], p[1317:1321], p[1352:1356], p[1356:1360]
    text = f"""NOT CARRIED from the FM-1 to "{name}"
Made from save {seq} of the FM-1: {bpm} BPM, swing {swing}, kit {kit}, a take of {n * 2 / FM_RATE:.2f} s.

Left out
- Bass notes: {per('bass')}. The bass is an FM synth part; the Sample has no such sound.
- Keys, notes or chords: {per('keys')}. The same.
- Scratches: {per('scratches')}. A scratch also stops the chop before it on the FM-1; here that chop plays on.
- Dirt on the sample: grit {dirt[0]}, wobble {dirt[1]}, vinyl {dirt[2]}. Echo on the sample and keys: {dirt[3]}.
- HS FX: tube {fx[0]}, mod {fx[1]}, space {fx[2]}, pump {fx[3]}.
- Machines: """ + ", ".join(f"{a} {MACHINE[mach[i]]}" for a, i in (("drums", 0), ("sample", 1), ("bass", 2), ("keys", 3))) + f""".
- Late feels: snare {late[0]} ms, hats {late[1]} ms, bass {late[2]} ms behind the beat, loose {late[3]}. Every hit is on its swung step here.
""" + (f"- Chops with no sound in them: {', '.join(map(str, silent))}, with {per('dead')} steps.\n" if silent else "") + \
      (f"- Chop, scratch and drum steps past the end of a shortened pattern: {per('hidden')}.\n" if any(c["hidden"] for c in count) else "") + """
Plays a little differently
- The closed hat stops the open hat on both. Here the open hat also stops the closed one, so on a step with both only one sounds.
- The FM-1 rounds off loud peaks of the whole beat; HS-DSB does not. If it clips, turn the two tracks down together.
- Sounds the FM-1 plays at half rate (the take, most drums) are a touch brighter here.
- Song mode is not switched on for you. The song itself is there, if the FM-1 had one.
"""
    return project, wavs, text, count, (slot, seq, n)

def write(out, project, wavs, text):
    d = pathlib.Path(out) / project["name"]
    if d.exists(): raise SystemExit(f"{d} is already there: give another --name.")
    (d / "samples").mkdir(parents=True)
    for f, x in wavs.items(): save_wav(d / f, x)
    (d / "NOT-CARRIED.txt").write_text(text)
    (d / "project.json").write_text(json.dumps(project, indent=1))   # last: without it HS-DSB does not list the folder
    return d

# ---- the check
def encode(x):                                   # adpcm.h's ad_put
    out, p, i = bytearray(take_bytes(len(x))), 0, 0
    for k, v in enumerate(x):
        b, q = k // BLK_N * BLK_B, k % BLK_N
        if not q: out[b:b + 3] = struct.pack("<hB", p, i)
        s, d, c = STEP[i], int(v) - p, 0
        if d < 0: c, d = 8, -d
        for bit, part in ((4, s), (2, s >> 1), (1, s >> 2)):
            if d >= part: c |= bit; d -= part
        p, i = nibble(p, i, c); out[b + 4 + q // 2] |= c << (4 if q & 1 else 0)
    return bytes(out)

def fake(ver, seq, take, n, bpm=90, **put):      # one slot; put: at_<offset in project_t>=bytes
    p = bytearray(SIZE); p[:9] = bytes([ver, bpm, 62, 2, 80, 80, 75, 60, 0]); p[23:31] = bytes([80] * 8); p[1328:1331] = b"\2\2\2"; more = bytearray(3 * PAT)
    for k, v in put.items():
        at = int(k[3:]); t = p if at < SIZE else more; at -= 0 if at < SIZE else SIZE; t[at:at + len(v)] = v
    h = struct.pack("<4sIII", b"DSB2", seq, n, crc(take)) + p[:{1: KIT, 2: FX, 3: SIZE}[ver]]
    if ver > 1: h += struct.pack("<I", crc(more))
    s = bytearray(b"\xff" * SLOT); h += struct.pack("<I", crc(h)); s[:len(h)] = h; s[SECTOR:SECTOR + len(take)] = take;
    s[SLOT - SECTOR:SLOT - SECTOR + len(more)] = more
    return bytes(s)

def selftest():
    x = np.round(9000 * np.sin(np.arange(3000) * 2 * np.pi * 220 / 22058.8)); t = encode(x); y = decode(t, 3000)
    err = 10 * np.log10((x[256:] ** 2).mean() / ((x - y)[256:] ** 2).mean()); assert err > 30, err
    assert crc(b"123456789") == 0xCBF43926 ^ 0xFFFFFFFF
    def refused(a, **k):
        try: newest(a, **k)
        except SystemExit as e: return str(e)
        raise AssertionError("not refused")
    a, b = fake(3, 4, t, 3000), fake(3, 5, t, 3000); bad = bytearray(b); bad[SECTOR + 9] ^= 1; broke = bytearray(b); broke[30] ^= 1; none = b"\xff" * SLOT
    assert newest(a + b)[0] == 1 and newest(b + a)[0] == 0 and newest(a + b, older=True)[0] == 0
    assert newest(a + bytes(bad))[0] == 0 and newest(a + bytes(broke))[0] == 0       # damaged sound, damaged header: the older save
    assert newest(fake(1, 9, t, 3000) + a)[0] == 0 and newest(fake(2, 9, t, 3000) + a)[0] == 0   # 0.2 and 0.3 layouts
    assert "No good" in refused(none + none) and "No good" in refused(bytes(broke) + none) and "No good" in refused(bytes(bad) + none)
    assert "empty take" in (m := refused(fake(3, 6, b"", 0) + a)) and "--older" in m and "empty take" in refused(fake(3, 6, b"", 0) + none)
    assert [tick(s, 50) for s in range(5)] == [0, 240, 480, 720, 960] and [tick(s, 75) for s in (1, 2, 3, 63)] == [360, 480, 840, 31 * 480 + 360]
    base = 661765 // 90; assert abs(tick(3, 62) / PPQN * 60 / 90 - (2 * base + 2 * base * 62 // 100) / FM_RATE) < .001    # engine.c's own sum
    q = fake(3, 1, t, 3000, at_1120=struct.pack("<IIbB", 1000, 2000, -5, 100), **{f"at_{A + 512 + 3}": b"\1\x11", f"at_{A + 576 + 3}": b"\x64\x64"})
    pj, wavs, text, count, _ = convert(q + none, "T"); pad = pj["pads"][0]["pp"]; note = pj["sequences"][0]["notes"]
    assert (pad["start"], pad["end"], pad["semi"]) == (frame(1000), frame(2000), -5) and abs(pad["start"] / RATE - 1000 / 22058.8) < 1e-4
    assert note == [[tick(3, 62), 240, 0, 0, velocity(100)]] and count[0]["scratches"] == 1 and "Scratches: 1 (A 1," in text
    z = resample(np.sin(np.arange(2000) * .1), 4000); assert np.abs(z[200:3800] - np.sin(np.arange(200, 3800) * .05)).max() < .01
    print(f"PASS selftest: ADPCM {err:.1f} dB, slots, refusals, swing, chop")

if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]: selftest(); sys.exit()
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("dump"); a.add_argument("out"); a.add_argument("--name", default="ZZ FM Beat"); a.add_argument("--older", action="store_true"); a = a.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9 _.-]{0,22}", a.name) or a.name[-1] == " ": raise SystemExit("The name: up to 23 letters, digits, spaces, _ - or .")
    if a.dump == "fm1":  # straight off the FM-1 on USB: read only, twice, and compared (as tests/hardware.py dump)
        sys.path.insert(0, str(SRC.parent / "tests")); import hardware
        u = hardware.Unit(); d = u.blocks(0x1A, 32768)
        assert all(d[k:k + 4096] == u.blocks(0x1A, 128, k // 32) for k in range(LO, HI, 0x8000)), "two reads differ"
    else: d = pathlib.Path(a.dump).read_bytes()
    if len(d) != 1 << 20: raise SystemExit(f"{a.dump} is {len(d)} bytes, not a dump of the whole 1 MiB flash.")
    project, wavs, text, count, (slot, seq, n) = convert(d[LO:HI], a.name, a.older); to = write(a.out, project, wavs, text)
    print(f"{to}\nsave {seq} (slot {slot}): {project['tempo'] / 1000:g} BPM, swing {project['swing']}, take {n * 2 / FM_RATE:.2f} s, {len(project['pads'])} chops, 8 drums")
    for c in count: print(f"  {c['name']}: {c['chops']} chop and {c['drums']} drum hits carried; left out: {c['scratches']} scratches, {c['bass']} bass, {c['keys']} keys")
