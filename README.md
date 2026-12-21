# NESTALGIA

A synth module for the M-VAVE FM-1 running the [fm1-dock](https://github.com/joakimeriksson/fm1-dock) firmware. It
plays the NES sound chip (2A03): two pulses, a triangle and noise, with the chip's nonlinear mix.

Never tried on a real FM-1 yet, only in [fm1-emu](https://github.com/joakimeriksson/fm1-emu).

## Controls

| Control | Does |
|---|---|
| PRESETS | 20 sounds: leads, bass, arps, game effects, noise drums |
| KNOB1..4 | duty, KEYS, detune, level (also CC 74, 71, 73, 72) |
| ALGORITHM | arp chord |
| SELECT | pitch sweep |
| ENV | page: attack, decay, sustain, release |
| ARP | page: chord, rate, sweep, order |
| LFO | page: vibrato depth, rate, delay, duty stepping |

Press ENV, ARP or LFO again to go back to the main page.

KEYS picks what the keys play: POLY (pulse 1, pulse 2 and triangle share the notes), PULSE, TRI, NOISE or UNI (two
detuned pulses). MIDI channels 2, 3 and 4 play pulse 2, triangle and noise. With KEYS on PULSE, channels 1..4 are the
chip's four channels.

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

## Not done

- Nothing is saved across power-off.
- Presets not tuned by ear yet.
- No DMC channel.
