#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Writes nes/nes_dmc.h: the DMC's own drum samples (synthesised here, no game's) and the chip's triangle/noise/DMC
mix. Run it again after changing a sample: python3 tools/dmc_gen.py"""
import math
from pathlib import Path

CPU = 1789773
RATE = [428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54]   # NTSC CPU cycles a bit


def kick(t):                                    # 155 Hz falling to 45 Hz: the phase is the pitch's integral
    return math.sin(2 * math.pi * (45 * t + 110 * 0.03 * (1 - math.exp(-t / 0.03)))) * math.exp(-t / 0.12)


seed = 1


def rnd():
    global seed
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
    return seed / 0x3FFFFFFF - 1


SAMPLES = [                                     # name, rate index, seconds, the wave -1..1 at t
    ("KICK", 12, 0.25, kick),
    ("SNARE", 15, 0.16, lambda t: 0.8 * rnd() * math.exp(-t / 0.05) + 0.5 * math.sin(2 * math.pi * 180 * t) * math.exp(-t / 0.03)),
    ("TIMPANI", 9, 0.5, lambda t: (math.sin(2 * math.pi * 65 * t) + 0.3 * math.sin(2 * math.pi * 130 * t)) * 0.77 * math.exp(-t / 0.25)),
]


def encode(rate, secs, wave):
    """1-bit delta: each bit moves the 7-bit DAC 2 up (1) or down (0). From 0, centred on 64, then back to 0."""
    sr = CPU / RATE[rate]
    d, bits = 0, []
    for i in range(int(secs * sr)):
        b = 64 + 60 * wave(i / sr) > d
        d = min(d + 2, 126) if b else max(d - 2, 0)
        bits.append(b)
    while d:                                    # home again, so the DAC (and the triangle's loudness) is where it was
        d -= 2
        bits.append(0)
    bits += [0] * (-len(bits) % 8)
    return bytes(sum(bits[i + k] << k for k in range(8)) for i in range(0, len(bits), 8))   # the chip reads LSB first


out = ["/* SPDX-License-Identifier: MIT */", "/* Made by tools/dmc_gen.py: do not edit. */",
       "/* the chip's mix, 40000 * 163.67 / (24329 / n + 100), n = 3 triangle + 2 noise + DMC */",
       "static const uint16_t TND_MIX[203] = {"]
tnd = [0] + [round(40000 * 163.67 / (24329 / n + 100)) for n in range(1, 203)]
out += ["    " + ", ".join(map(str, tnd[i:i + 16])) + "," for i in range(0, 203, 16)]
out.append("};")
for name, rate, secs, wave in SAMPLES:
    data = encode(rate, secs, wave)
    out.append(f"static const uint8_t DMC_{name}[{len(data)}] = {{")
    out += ["    " + ",".join(f"0x{b:02X}" for b in data[i:i + 24]) + "," for i in range(0, len(data), 24)]
    out.append("};")
out.append("static const struct { const uint8_t *d; uint16_t len; uint16_t inc; } DMC[] = {   /* inc: bits a frame, Q16 */")
for name, rate, secs, wave in SAMPLES:
    out.append(f"    {{DMC_{name}, sizeof DMC_{name}, {round(CPU / RATE[rate] * 65536 / 44100)}u}},   /* {name}, rate {rate} */")
out.append("};")
Path(__file__).resolve().parents[1].joinpath("nes/nes_dmc.h").write_text("\n".join(out) + "\n")
