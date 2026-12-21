# NESTALGIA

A synth module for the M-VAVE FM-1 running the [fm1-dock](https://github.com/joakimeriksson/fm1-dock) firmware. It
plays the NES sound chip (2A03): two pulses, a triangle, noise and the DMC's samples, with the chip's nonlinear mix.

## Controls

| Control | Does |
|---|---|
| PRESETS | 24 sounds: leads, bass, arps, game effects, noise drums, a drum kit |
| KNOB1..4 | duty, KEYS, detune, level (also CC 74, 71, 73, 72) |
| ALGORITHM | arp chord |
| SELECT | pitch sweep |
| ENV | page: attack, decay, sustain, release |
| ARP | page: chord, rate, sweep, order |
| LFO | page: vibrato depth, rate, delay, duty movement (LFO, RISE, FALL, BUZZ) |
| FX | page: pulse 2's own duty, echo, glide, DMC level |

Press ENV, ARP, LFO or FX again to go back to the main page.

KEYS picks what the keys play: POLY (pulse 1, pulse 2 and triangle share the notes), PULSE, TRI, NOISE, UNI (two
detuned pulses) or DRUM (a kit on triangle, noise and DMC, by note name). MIDI channels 2..5 play pulse 2, triangle,
noise and the DMC. With KEYS on PULSE, channels 1..5 are the chip's five channels.

FX adds the tricks of NES sound drivers: echo (pulse 2 repeats pulse 1, later and softer), glide between notes, and the
DMC level, which makes the triangle and noise quieter as games did.

Like the real chip, the triangle has no volume, and pitch snaps to the chip's 11-bit timer, so notes are a little off.

## Build and test

Set up `deps/` and the JieLi toolchain first, as described in [CLAUDE.md](CLAUDE.md). Then:

```sh
./test.sh
```

This checks the engine natively, builds `deps/fm1-dock/build/modules/nes.dock`, and runs the module in fm1-emu.

## Install

Deploy the built module to an FM-1 that runs fm1-dock:

```sh
uv run --with python-rtmidi deps/fm1-dock/tools/dock.py deploy deps/fm1-dock/build/modules/nes.dock
```

