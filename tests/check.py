#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tests/check.py native   the engine alone (cc, no toolchain): pitch, duty, triangle, noise, levels
tests/check.py emu NES.dock   the module in fm1-emu: starts, no fault, render load, sound per channel"""
import math, os, re, struct, subprocess, sys, wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOCK = ROOT / "deps/fm1-dock"
SR = 44100
fails = 0


def ok(name, cond, got):
    global fails
    fails += not cond
    print(f"{'ok  ' if cond else 'FAIL'} {name}: {got}")


def host(*args):
    raw = subprocess.run([ROOT / "build/nes_host", *map(str, args)], check=True, capture_output=True).stdout
    return struct.unpack(f"<{len(raw) // 2}h", raw)


def freq(x):                                    # rising crossings of the mean
    m = sum(x) / len(x)
    return sum(a < m <= b for a, b in zip(x, x[1:])) * SR / len(x)


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x))


def bin_amp(x, f):                              # one DFT bin
    w = 2 * math.pi * f / SR
    return math.hypot(sum(v * math.cos(w * i) for i, v in enumerate(x)), sum(v * math.sin(w * i) for i, v in enumerate(x)))


def corr(x, lag):
    m = sum(x) / len(x)
    a, b = [v - m for v in x[:-lag]], [v - m for v in x[lag:]]
    return sum(p * q for p, q in zip(a, b)) / math.sqrt(sum(p * p for p in a) * sum(q * q for q in b))


def native():
    P, T, N = 1, 2, 3                           # MIDI channels of pulse 2, triangle, noise
    x = host("on", P, 69, 127, "r", 1000, "off", P, 69, "r", 500)
    f = freq(x[:SR])
    ok("pulse A4 pitch", 438 < f < 443, f"{f:.1f} Hz")
    f = 1789773 / (16 * 254)                    # the timer's own pitch: the bins must sit on it
    r = bin_amp(x[4410:13230], 3 * f) / bin_amp(x[4410:13230], f)
    ok("pulse 3rd harmonic ~1/3", 0.25 < r < 0.42, f"{r:.3f}")
    ok("note off is silent", max(map(abs, x[-SR // 4:])) < 20, max(map(abs, x[-SR // 4:])))
    x = host("set", 0, 1, "on", P, 69, 127, "r", 500)[SR // 10:]
    mid = (max(x) + min(x)) / 2
    d = sum(v > mid for v in x) / len(x)
    ok("duty 25 %", 0.23 < d < 0.27, f"{d:.3f}")
    x = host("on", T, 69, 127, "r", 500)
    y = host("on", T, 69, 20, "r", 500)
    f = freq(x[2205:])
    ok("triangle A4 pitch", 438 < f < 443, f"{f:.1f} Hz")
    f = 1789773 / (32 * 127)
    r = bin_amp(x[4410:13230], 3 * f) / bin_amp(x[4410:13230], f)
    ok("triangle 3rd harmonic ~1/9", 0.07 < r < 0.16, f"{r:.3f}")
    ok("triangle ignores velocity", x == y, "same samples")
    lag = round(93 * 4068 * SR / 1789773)       # the short mode's 93 steps at the slowest rate
    s, l = host("on", N, 48, 127, "r", 1500), host("on", N, 64, 127, "r", 1500)
    ok("noise short mode repeats", corr(s[4410:], lag) > 0.8, f"{corr(s[4410:], lag):.2f} at lag {lag}")
    ok("noise long mode does not", abs(corr(l[4410:], lag)) < 0.3, f"{corr(l[4410:], lag):.2f}")
    x = host("set", 1, 15, "on", P, 69, 127, "r", 400)
    ok("decay 15 ends in 62 ms", rms(x[:2205]) > 1000 and max(map(abs, x[SR // 5:])) < 20, f"{rms(x[:2205]):.0f} then {max(map(abs, x[SR // 5:]))}")
    x = host("on", 0, 60, 127, "on", 0, 64, 127, "on", 0, 67, 127, "on", N, 60, 127, "r", 2000)   # POLY: three keys + noise
    ok("all four channels under full scale", 8000 < max(map(abs, x)) < 32767, max(map(abs, x)))
    f = 1789773 / (16 * 254)
    a, b = host("set", 2, 1, "on", 0, 69, 127, "r", 600), host("set", 2, 1, "set", 4, 1, "on", 0, 69, 127, "r", 600)
    ra, rb = (bin_amp(v[4410:], 2 * f) / bin_amp(v[4410:], f) for v in (a, b))
    ok("octave arp adds the octave", ra < 0.05 and rb > 0.15, f"2f/f {ra:.3f} without, {rb:.3f} with")
    x = host("set", 2, 1, "set", 5, 8, "on", 0, 69, 127, "r", 1000)
    ok("sweep up ends the note by itself", rms(x[:2205]) > 1000 and max(map(abs, x[SR // 2:])) < 20, f"{rms(x[:2205]):.0f} then {max(map(abs, x[SR // 2:]))}")
    x = host("set", 2, 2, "set", 5, -8, "on", 0, 69, 127, "r", 1000)
    ok("triangle sweep down (a tom) ends too", rms(x[:2205]) > 500 and max(map(abs, x[SR // 2:])) < 20, f"{rms(x[:2205]):.0f} then {max(map(abs, x[SR // 2:]))}")
    a, b = host("set", 2, 1, "on", 0, 69, 127, "r", 1000), host("set", 2, 4, "on", 0, 69, 127, "r", 1000, "off", 0, 69, "r", 100)
    ok("UNI plays both pulses", rms(b[4410:SR]) > 1.2 * rms(a[4410:]) and max(map(abs, b[-2205:])) < 20, f"rms {rms(a[4410:]):.0f} -> {rms(b[4410:SR]):.0f}")
    a, b = host("set", 2, 1, "on", 0, 69, 127, "r", 500), host("set", 2, 1, "set", 11, 7, "on", 0, 69, 127, "r", 500)
    ok("level 7 is half", 0.45 < rms(b[4410:]) / rms(a[4410:]) < 0.55, f"{rms(b[4410:]) / rms(a[4410:]):.2f}")
    f = 1789773 / (16 * 254)
    b = host("set", 2, 1, "set", 15, 1, "on", 0, 69, 127, "r", 1200)
    ra, rb = (bin_amp(v[4410:], 2 * f) / bin_amp(v[4410:], f) for v in (a, b))
    ok("pwm moves the duty off 50 %", ra < 0.05 and rb > 0.15, f"2f/f {ra:.3f} without, {rb:.3f} with")
    x = host("set", 2, 1, "set", 6, 8, "on", 0, 69, 127, "r", 800)   # 15 steps of 8 / 240 s
    ok("attack 8 rises over 0.5 s", rms(x[:2205]) < 0.4 * rms(x[-4410:]), f"{rms(x[:2205]):.0f} -> {rms(x[-4410:]):.0f}")
    x = host("set", 2, 1, "set", 1, 15, "set", 7, 6, "on", 0, 69, 127, "r", 600)
    full = host("set", 2, 1, "on", 0, 69, 127, "r", 600)
    r = rms(x[-4410:]) / rms(full[-4410:])
    ok("sustain 6 holds a lower level", 0.25 < r < 0.6, f"{r:.2f} of full")
    x = host("set", 2, 1, "set", 8, 12, "on", 0, 69, 127, "r", 200, "off", 0, 69, "r", 600)
    a, b = SR // 5 + 2205, SR // 5 + 6615
    ok("release 12 rings on, then ends", rms(x[a:b]) > 300 and max(map(abs, x[-4410:])) < 20, f"{rms(x[a:b]):.0f} then {max(map(abs, x[-4410:]))}")
    x = host("on", 0, 60, 127, "on", 0, 64, 127, "on", 0, 67, 127, "off", 0, 60, "off", 0, 64, "off", 0, 67, "r", 300)
    ok("POLY releases every key", max(map(abs, x[-4410:])) < 20, max(map(abs, x[-4410:])))
    a = host("on", P, 69, 127, "r", 100, "on", P, 69, 127, "r", 50)[4410:5410]   # the same note again, 1 ms apart:
    b = host("on", P, 69, 127, "r", 101, "on", P, 69, 127, "r", 50)[4454:5454]   # without the reset, 0.44 cycles off
    r = sum(p * q for p, q in zip(a, b)) / math.sqrt(sum(p * p for p in a) * sum(q * q for q in b))
    ok("a note restarts the pulse's steps", r > 0.95, f"{r:.2f}")
    x = host("set", 16, 2, "on", P, 69, 127, "r", 500)[SR // 10:]
    mid = (max(x) + min(x)) / 2
    d = sum(v > mid for v in x) / len(x)
    ok("duty2 gives pulse 2 its own duty (25 %)", 0.23 < d < 0.27, f"{d:.3f}")
    x = host("set", 15, 3, "on", P, 69, 127, "r", 500)[SR // 5:]   # FALL from 50 %: 12.5 % after 1/15 s
    mid = (max(x) + min(x)) / 2
    d = sum(v > mid for v in x) / len(x)
    ok("duty FALL ends at 12.5 %", 0.11 < d < 0.14, f"{d:.3f}")
    x = host("on", 4, 36, 127, "r", 500)
    ok("DMC plays a sample, then rests", rms(x[:SR // 5]) > 500 and max(map(abs, x[-2205:])) < 20, f"rms {rms(x[:SR // 5]):.0f} then {max(map(abs, x[-2205:]))}")
    a, b = host("on", T, 57, 127, "r", 500), host("set", 17, 15, "on", T, 57, 127, "r", 500)
    r = rms(b[4410:]) / rms(a[4410:])
    ok("DAC 15 makes the triangle quieter", r < 0.75, f"{r:.2f} of DAC 0")
    w = slice(int(0.21 * SR), int(0.29 * SR))   # echo 6: 0.2 s later, the note 0..0.1 s
    a = host("set", 2, 1, "on", 0, 69, 127, "r", 100, "off", 0, 69, "r", 500)
    b = host("set", 2, 1, "set", 18, 6, "on", 0, 69, 127, "r", 100, "off", 0, 69, "r", 500)
    ok("echo plays pulse 1 again on pulse 2", rms(a[w]) < 20 and rms(b[w]) > 300 and max(map(abs, b[-2205:])) < 20, f"rms {rms(a[w]):.0f} -> {rms(b[w]):.0f}")
    x = host("set", 2, 1, "set", 19, 8, "on", 0, 57, 127, "r", 300, "on", 0, 69, 127, "r", 600)
    f1, f2 = freq(x[13230:15435]), freq(x[-4410:])
    ok("glide slides to the new note", 230 < f1 < 400 and 438 < f2 < 443, f"{f1:.0f} Hz, then {f2:.1f} Hz")
    x = host("set", 2, 1, "set", 9, 8, "set", 20, 12, "on", 0, 69, 127, "r", 500)   # START +12, a step 133 ms
    f1, f2 = freq(x[441:5292]), freq(x[-4410:])
    ok("START plays the first step an octave up, once", 870 < f1 < 890 and 436 < f2 < 444, f"{f1:.0f} Hz, then {f2:.1f} Hz")
    x = host("set", 2, 5, "on", 0, 42, 127, "r", 300)       # DRUM: F# the closed hat
    ok("DRUM hat is short", rms(x[:2205]) > 300 and max(map(abs, x[SR // 5:])) < 20, f"rms {rms(x[:2205]):.0f} then {max(map(abs, x[SR // 5:]))}")
    x = host("set", 2, 5, "on", 0, 46, 127, "off", 0, 46, "r", 300)   # A# the open hat: its key up ignored
    ok("DRUM plays out after the key up", rms(x[4410:8820]) > 200, f"rms {rms(x[4410:8820]):.0f}")
    x = host("set", 2, 5, "on", 0, 36, 127, "r", 300)       # C the drivers' kick
    ok("DRUM kick (triangle + noise), then rests", rms(x[:SR // 10]) > 500 and max(map(abs, x[-2205:])) < 20, f"rms {rms(x[:SR // 10]):.0f} then {max(map(abs, x[-2205:]))}")
    x = host("set", 2, 5, "on", 0, 37, 127, "r", 300)       # C# the DMC's kick
    ok("DRUM DMC kick", rms(x[:SR // 5]) > 500, f"rms {rms(x[:SR // 5]):.0f}")


SHIFT = 1000   # ms: the script and its windows start later, as the deploy grows (8.2 s at 15.6 KB)


def emu(dock):
    out = ROOT / "build/emu/nes"
    keys = ("8000:m90457f,9000:m804500,"        # ch 1 (POLY -> pulse 1) A4
            "9200:m92457f,10200:m824500,"       # ch 3 triangle A4
            "10400:m93407f,11000:m834000,"      # ch 4 noise
            "11200:e3:1,11400:20,12000:20^,"    # KNOB2 -> KEYS PULSE, then a panel key
            "12300:e6:6,12600:e1:1,12900:e0:2,13200:m913c7f,"   # preset 7 (HOLLOW), ALGORITHM arp MAJ -> MIN, SELECT sweep +2, pulse 2 lit
            "13500:9,13600:9^,13800:e6:1,14100:9,14200:9^")   # SAVE, PRESETS: slot 8, SAVE: the sound into PLUCK
    keys = ",".join(f"{int(t) + SHIFT}:{e}" for t, e in (k.split(":", 1) for k in keys.split(",")))
    env = dict(os.environ, FM1_STRICT="1")
    env.setdefault("FM1_LIVE", str(ROOT / "deps/fm1-emu/fm1-live"))
    subprocess.run([sys.executable, DOCK / "tools/dock.py", "emu", "--fwsc", ROOT / "deps/fm1-dock.fwsc",
                    "--deploy", dock, "--ms", str(15000 + SHIFT), "--keys", keys, "--out", out], check=True, env=env)
    log = (out / "log.txt").read_text()
    ok("module started", "nes: ready" in log and re.search(r"started \w+\n\d+ NESTALGIA", log), "log")
    ok("no fault", "strikes: none" in log, "strikes: none")
    ok("SAVE, PRESETS, SAVE saves to the slot picked", "nes: saved to 00000008" in log, "nes: saved to 8")
    m = re.search(r"worst \d+ \(([\d.]+) %\), (\d+) overruns", log)
    ok("render load under 80 %", m and float(m[1]) < 80 and m[2] == "0", m and f"worst {m[1]} %, {m[2]} overruns")
    with wave.open(str(out / "audio.wav")) as w:
        raw = w.readframes(w.getnframes())
    x = struct.unpack(f"<{len(raw) // 2}h", raw)[::2]

    late = (15000 + SHIFT) / 1000 - len(x) / SR                   # the recording starts after the boot: script time - late

    def win(a, b):
        return x[int((a + SHIFT / 1000 - late) * SR):int((b + SHIFT / 1000 - late) * SR)]
    ok("no thump when the module starts", max(map(abs, win(2.5, 7.9))) < 30, max(map(abs, win(2.5, 7.9))))
    ok("silent before the first note", rms(win(7, 7.9)) < 30, f"{rms(win(7, 7.9)):.0f}")
    f = freq(win(8.2, 8.9))
    ok("pulse: sound at A4", rms(win(8.2, 8.9)) > 500 and 438 < f < 443, f"rms {rms(win(8.2, 8.9)):.0f}, {f:.1f} Hz")
    f = freq(win(9.4, 10.1))
    ok("triangle: sound at A4", rms(win(9.4, 10.1)) > 500 and 438 < f < 443, f"rms {rms(win(9.4, 10.1)):.0f}, {f:.1f} Hz")
    ok("noise: sound", rms(win(10.5, 10.9)) > 200, f"rms {rms(win(10.5, 10.9)):.0f}")
    ok("panel key after KNOB2: sound", rms(win(11.5, 11.9)) > 500, f"rms {rms(win(11.5, 11.9)):.0f}")
    ok("silent after the last panel key", rms(win(12.15, 12.28)) < 30, f"{rms(win(12.15, 12.28)):.0f}")
    ok("under 16-bit full scale", max(map(abs, x)) < 32767, max(map(abs, x)))
    print(f"screen: {out / 'panel.png'}")


if len(sys.argv) > 1 and sys.argv[1] == "native":
    native()
elif len(sys.argv) > 2 and sys.argv[1] == "emu":
    emu(Path(sys.argv[2]).resolve())
else:
    sys.exit(__doc__)
sys.exit(1 if fails else 0)
