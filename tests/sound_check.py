#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""ZWIELICHT's sound check: the firmware on the computer (the host build), driven through the FM-1's panel.

  python3 tests/sound_check.py

  NOTES     every key, only the NOTE: its pitch (an octave above the key's name on a piano, as ZWIELICHT plays it)
  TONES     undertones 4, 5, 6, 8 of a key: all four are there, at the note's frequency divided by 4, 5, 6, 8
  SIDES     SEL tapped: the tones of side B, and the ones only side A has are gone
  MIRROR    SEL held: the same divisions multiplied (4, 5, 6, 8 over 32); let go: the undertones again
  SMOOTH    A / B, MIRROR and the SEQ's glide under a held chord: no click
  ARP       the wave brings one tone after another forward, and the chord never stops
  LATCH     hold ARP: the chord sounds on after the key is let go; hold it again: it ends
  SEQ       two chords recorded by holding keys: their lengths, their tones, in a loop; stopped: silence
  SOUNDS    every factory sound: LEVEL (RMS while it plays), PEAK, DC
  WORST     everything up: four keys and the SEQ, all tones, the formants, the space, the echo, the LFO
  SILENCE   a while after the last key: nothing
A scenario FAILS when PEAK > 17500 (the soft ceiling sits at 16000), the DC > 300, or something above does not happen.
The WAVs: build/host/check/."""
import array
import math
import subprocess
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build/host/check"
BIN = OUT / "dinghy"
FS = 44100

OCT_DN, OCT_UP, FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC = range(14)
E_SEL, E_ALG, K1, K2, K3, K4, E_PRE = range(7)
FACTORY = ["DUSK", "TWO LIGHTS", "SLOW WAVES", "GLASS HOUR", "NIGHT TRAIN", "LOW CHOIR", "PIPES", "FIRST STAR"]
E4 = 1 << 11                                    # the key; it sounds E5, 659.26 Hz
NOTE = 659.2551
fails = []


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    subprocess.run(["cc", "-O2", "-Wall", "-Wno-unused-function", "-DDINGHY_HOST", '-DAPP_VER="check"',
                    "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", "-o", str(BIN), "firmware/src/dinghy.c"],
                   cwd=ROOT, check=True)


def run(name, lines, end):
    script = OUT / f"{name}.txt"
    script.write_text("\n".join(lines + [f"{end} end"]) + "\n")
    subprocess.run([str(BIN), str(OUT / name), str(script)], cwd=ROOT, check=True, capture_output=True, text=True)
    with wave.open(str(OUT / f"{name}.wav")) as w:
        a = array.array("h", w.readframes(w.getnframes()))
    return [(a[i] + a[i + 1]) / 2 for i in range(0, len(a), 2)]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x)) if x else 0.0


def seg(a, t0, t1):
    return a[int(t0 * FS):int(t1 * FS)]


def level_at(x, f):
    """how much of the frequency f there is (Goertzel, a Hann window)"""
    n = len(x)
    c = 2 * math.cos(2 * math.pi * f / FS)
    s1 = s2 = 0.0
    for i, v in enumerate(x):
        s1, s2 = v * (0.5 - 0.5 * math.cos(2 * math.pi * i / (n - 1))) + c * s1 - s2, s1
    return math.sqrt(max(0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) * 4 / n


def freq(x):
    """The frequency of a clean tone: upward zero crossings, interpolated."""
    c = []
    for i in range(1, len(x)):
        if x[i - 1] < 0 <= x[i]:
            c.append(i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]))
    return (len(c) - 1) * FS / (c[-1] - c[0]) if len(c) > 2 else 0.0


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        fails.append(what)


def jump(x):
    """the biggest step from one sample to the next, against the usual one: a click stands out"""
    d = sorted(abs(x[i] - 2 * x[i - 1] + x[i - 2]) for i in range(2, len(x)))
    return d[-1] / max(1.0, d[int(len(d) * 0.999)])


# DRY: no reverb, ensemble, echo; TRIANGLE (few overtones), no formants, bright; no drift; quick ATTACK and RELEASE
DRY = [f"100 btn {FX}", f"110 enc {K2} -50", f"120 enc {K3} -50", f"130 enc {K4} -50",
       f"200 btn {EDIT}", f"210 enc {K1} -50", f"220 enc {K3} -50", f"230 enc {K4} 50",
       f"250 btn {EDIT}", f"260 enc {K4} -50",
       f"300 btn {ENV}", f"310 enc {K1} -50", f"320 enc {K4} -50", f"330 enc {K3} 50", f"400 btn {HOME}"]
FAST = [f"420 enc {E_SEL} -50", f"430 enc {E_SEL} 10"]                   # SLIDE short


def notes():
    print("NOTES")
    lines = DRY + [f"450 enc {k} -16" for k in (K1, K2, K3, K4)] + [f"460 btn {EDIT}", f"470 enc {K1} 50", f"500 btn {HOME}"]
    t = 1000
    for k in range(27):
        lines += [f"{t} keys {1 << k}", f"{t + 400} keys 0"]
        t += 500
    a = run("notes", lines, t + 200)
    worst = 0.0
    for k in range(27):
        f = freq(seg(a, 1.12 + k * 0.5, 1.38 + k * 0.5))
        c = 1200 * math.log2(f / (440 * 2 ** ((53 + k + 12 - 69) / 12))) if f else 9999
        worst = max(worst, abs(c))
    check(worst <= 4, f"27 keys, F4..G6, within {worst:.1f} cents")


def chord(a, t0, t1, want, absent=()):
    x = seg(a, t0, t1)
    lv = [level_at(x, f) for f in want]
    no = [level_at(x, f) for f in absent]
    ok = min(lv) > 150 and (not no or max(no) < min(lv) / 6)
    return ok, " ".join(f"{f:.1f}:{v:.0f}" for f, v in zip(want, lv)) + (("  not " + " ".join(f"{f:.1f}:{v:.0f}" for f, v in zip(absent, no))) if no else "")


U = [NOTE / d for d in (4, 5, 6, 8)]
B = [NOTE / d for d in (3, 4, 6, 9)]
M = [NOTE * d / 32 for d in (4, 5, 6, 8)]


def tones():
    print("TONES, SIDES, MIRROR")
    a = run("tones", DRY + FAST + [f"1000 keys {E4}", f"3000 btn {SEL}", f"5000 btn {SEL}", f"7000 btndown {SEL}",
                                   f"9000 btnup {SEL}", "11000 keys 0"], 11500)
    for what, t0, want, absent in (("undertones 4 5 6 8", 1.5, U, [M[1], M[2], B[3]]), ("side B: 3 4 6 9", 3.8, B, [U[1], U[3]]),
                                   ("side A again", 5.8, U, [B[3]]), ("MIRROR: x 4 5 6 8", 7.9, M, [U[1], U[2]]),
                                   ("let go: the undertones", 9.8, U, [M[1], M[2]])):
        ok, s = chord(a, t0, t0 + 1.0, want, absent)
        check(ok, f"{what:24s} {s}")
    j = jump(seg(a, 1.5, 10.8))
    check(j < 6, f"SMOOTH: the biggest jump in all these changes {j:.1f} times the usual")


def arp():
    print("ARP")
    on = DRY + [f"500 btn {ARP}", f"520 btn {ARP}", f"540 enc {K2} -50", f"560 enc {K3} 50", f"1000 keys {E4}", "9000 keys 0"]
    a = run("arp", on, 9500)
    order = []
    for k in range(8):                          # RATE 1/4 at 120: a tone every half second, the highest first
        x = seg(a, 1.0 + 0.5 * k - 0.1 if k else 1.0, 1.0 + 0.5 * k + 0.1)
        lv = [level_at(x, f) for f in U]
        order.append(lv.index(max(lv)))
    check(order == [0, 1, 2, 3] * 2, f"BLEND 0: the tones come forward one by one, down: {order}")
    b = run("arpsoft", DRY + [f"500 btn {ARP}", f"520 btn {ARP}", f"560 enc {K3} -15", f"1000 keys {E4}", "9000 keys 0"], 9500)
    quiet = min(rms(seg(b, 1.5 + 0.1 * i, 1.6 + 0.1 * i)) for i in range(70))
    check(quiet > 300, f"BLEND 50, DEPTH 50: the chord never stops (the quietest tenth of a second: RMS {quiet:.0f})")


def latch():
    print("LATCH")
    a = run("latch", DRY + [f"500 btndown {ARP}", f"1400 btnup {ARP}", f"1500 btn {HOME}", f"2000 keys {E4}", "2500 keys 0",
                            f"5000 btndown {ARP}", f"5900 btnup {ARP}"], 7500)
    x, y = rms(seg(a, 3.5, 4.8)), rms(seg(a, 6.8, 7.4))
    check(x > 300 and y < 10, f"hold ARP: the key let go sounds on (RMS {x:.0f}); again: it ends ({y:.0f})")


def seq():
    print("SEQ")
    # REC; E4 for 2 s (4 beats at 120), G4 for 1 s (2 beats) with side B's tones; REC; PLAY
    a = run("seq", DRY + FAST + [f"450 btn {SEQ}", f"460 enc {K3} -50", f"470 enc {K3} 5", f"500 btn {REC}", f"1000 keys {E4}",
                                 "3000 keys 0", f"3100 btn {SEL}", f"3300 keys {1 << 14}", "4300 keys 0", f"4600 btn {REC}",
                                 f"5000 btn {PLAY}", f"11200 btn {PLAY}"], 13000)
    G = [783.9909 / d for d in (3, 4, 6, 9)]
    for what, t0, t1, want, absent in (("the first chord, 4 beats", 5.4, 6.9, U, [G[0], G[3]]), ("the second, 2 beats", 7.4, 7.95, G, [U[0], U[2]]),
                                       ("round again", 8.4, 9.9, U, [G[0], G[3]]), ("and again", 10.4, 10.95, G, [U[0], U[2]])):
        ok, s = chord(a, t0, t1, want, absent)
        check(ok, f"{what:24s} {s}")
    j = jump(seg(a, 5.4, 11.0))
    check(j < 6, f"SMOOTH: sliding from chord to chord, the biggest jump {j:.1f} times the usual")
    end = rms(seg(a, 12.3, 12.9))
    check(end < 10, f"PLAY again: it ends (RMS {end:.0f})")


def measure(name, a, t0, t1, low=700):
    s = seg(a, t0, t1)
    lev, peak, dc = rms(s), max(abs(v) for v in a), sum(s) / max(1, len(s))
    check(peak <= 17500 and abs(dc) <= 300 and lev > low, f"{name:14s} LEVEL {lev:6.0f}  PEAK {peak:6.0f}  DC {dc:+5.0f}")


def sounds():
    print("SOUNDS")
    for i, name in enumerate(FACTORY):
        lines = [f"100 enc {E_PRE} {i}"] if i else []
        lines += [f"1000 keys {E4}", f"4000 keys {1 << 14}", f"7000 keys {1 << 9 | 1 << 2}", f"9500 btn {SEL}", "12000 keys 0"]
        measure(name, run(f"sound{i}", lines, 15000), 1.5, 12.0)


def worst():
    print("WORST")
    lines = [f"100 btn {EDIT}", f"120 enc {K1} 50", f"140 enc {K3} 50", f"160 enc {K4} 50",       # TONE: PULSE, FORMANT, BRIGHT
             f"200 btn {EDIT}", f"220 enc {K1} 50", f"240 enc {K3} 50", f"260 enc {K4} 50",       # MIX: NOTE, WIDTH, DRIFT
             f"300 btn {ENV}", f"320 enc {K1} -50", f"340 enc {K3} 50",
             f"400 btn {FX}", f"420 enc {K1} 50", f"440 enc {K2} 50", f"460 enc {K3} 50", f"480 enc {K4} 50",
             f"500 btn {LFO}", f"520 btn {LFO}", f"540 enc {K3} 50", f"600 btn {ARP}", f"620 btn {ARP}",
             f"700 btn {HOME}", f"900 btn {PLAY}", "1000 keys 0x4892", f"4000 btndown {SEL}", f"6000 btnup {SEL}"]
    a = run("worst", lines + ["8000 keys 0", f"8000 btn {PLAY}"], 30000)
    measure("EVERYTHING", a, 1.5, 8.0)
    end = max(abs(v) for v in seg(a, 28.0, 29.9))
    check(end < 30, f"SILENCE, 20 s later: the peak {end:.0f}")


build()
notes()
tones()
arp()
latch()
seq()
sounds()
worst()
print("\n" + ("ALL PASSED" if not fails else f"{len(fails)} FAILED"))
sys.exit(1 if fails else 0)
