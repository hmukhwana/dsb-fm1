"""powercut.py [rounds] [rehearse]: saves over and over with a new tempo each time while a person switches the unit off.
After each cut the beat that opens must be a whole one: the last that finished saving, or the one being saved."""
import sys, time
rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3; rehearse = "rehearse" in sys.argv; sys.argv = ["x"]
sys.path.insert(0, __file__.rsplit("/", 1)[0])
import hardware as h
def say(*a): print(time.strftime("%H:%M:%S"), *a, flush=True)
u = h.Unit(); r = u.report(); assert r["samples"] and not r["mode"] and not r["play"] & 1, "record first, and stop"
take = u.take(); u.btn("HOME"); ok = True
bpm = lambda: u.project()[1]
for n in range(rounds):
    done = u.until_ready(); u.cc(3); r = u.until_ready(); last = (r["seq"], u.project()); assert r["save"] == 1
    say(f"round {n + 1}: saving over and over. SWITCH OFF NOW"); saves = 0; now = last; good = 0.; t0 = 0.; mode = 0; end = time.monotonic() + 900
    try:
        while time.monotonic() < end:
            u.cc(2 << 4 | (9 if saves // 20 % 2 == 0 else 7), 105); time.sleep(.03); now = (last[0] + 1, u.project()); assert now[1][1] != last[1][1], "the tempo did not move"
            t0 = time.monotonic(); u.cc(31 + 34 if rehearse and saves == 3 else 3); mode = 5; time.sleep(.01)
            while True:
                r = u.report()
                if r["save"] == 0 and r["mode"] != 5: raise ConnectionResetError  # back already: it restarted between two questions
                good = time.monotonic(); mode = r["mode"]
                if not mode and good - t0 > .3: break
                if good - t0 > 20: raise AssertionError("a save hangs")
            assert r["save"] == 1 and r["seq"] == now[0], (r["save"], r["seq"], now[0]); last = now; saves += 1
        raise SystemExit("nobody switched it off")
    except AssertionError: raise
    except BaseException as e:
        if "nobody" in str(e) or isinstance(e, KeyboardInterrupt): raise
        say(f"gone after {saves} saves; last heard {good - t0:.2f} s into a save, " + ("MID-SAVE" if mode == 5 else "between saves"))
    try: u.up.midi.close()
    except Exception: pass
    time.sleep(1); u.open(wait=900)
    for again in range(6):  # the switch can bounce, or be used twice
        try: r = u.until_ready(); p = u.project(); t = u.take(); break
        except (SystemExit, Exception) as e:
            say("went quiet again while being checked:", e, "- trying again")
            try: u.up.midi.close()
            except Exception: pass
            time.sleep(1); u.open(wait=900)
    else: raise SystemExit("FAIL powercut: it never stays")
    boot = r["save"] == 0 and r["now_max_us"] < 5803
    which = "the last finished save" if (r["seq"], p) == last else "the save in progress" if (r["seq"], p) == now else "NEITHER"
    good_ = r["load"] == 1 and t == take and which != "NEITHER"; ok &= good_ and boot
    say(f"round {n + 1}: back. {'restarted' if boot else 'DID NOT RESTART: only the cable?'}; opened {which} (seq {r['seq']}, tempo {p[1]}, last {last[0]}/{last[1][1]}, going {now[0]}/{now[1][1]}); sample whole: {t == take} -> {'OK' if good_ else 'FAIL'}")
print("PASS powercut" if ok else "FAIL powercut")
