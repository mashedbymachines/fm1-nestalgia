# NESTALGIA

A synth module for the M-VAVE FM-1 running the [fm1-dock](https://github.com/joakimeriksson/fm1-dock) firmware. It
plays the NES sound chip (2A03): two pulses, a triangle, noise and the DMC's samples, with the chip's nonlinear mix.

## Controls

| Control | Does |
|---|---|
| PRESETS | 31 sounds, in groups: synths (leads, pads, arps), bass, noise and drums, game effects |
| SAVE | keeps your changes: SAVE, PRESETS to pick the preset to overwrite, SAVE again (any other button cancels) |
| KNOB1..4 | duty, KEYS, detune, level (also CC 74, 71, 73, 72) |
| ALGORITHM | arp chord |
| SELECT | pitch sweep |
| ENV | page: attack, decay, sustain, release |
| ARP | page: chord, rate, start (a one-off first step, in semitones), order |
| LFO | page: vibrato depth, rate, delay, duty movement (LFO, RISE, FALL, BUZZ) |
| FX | page: pulse 2's own duty, echo, glide, DMC level |

Press ENV, ARP, LFO or FX again to go back to the main page.

Saved presets stay over power-off. To get the factory presets back, erase NESTALGIA's presets in the Presets box on
the [fm1-dock page](https://joakimeriksson.github.io/fm1-dock/).

KEYS picks what the keys play: POLY (pulse 1, pulse 2 and triangle share the notes), PULSE, TRI, NOISE, UNI (two
detuned pulses) or DRUM (a kit on triangle, noise and DMC, by note name). MIDI channels 2..5 play pulse 2, triangle,
noise and the DMC. With KEYS on PULSE, channels 1..5 are the chip's five channels.

FX adds the tricks of NES sound drivers: echo (pulse 2 repeats pulse 1, later and softer), glide between notes, and the
DMC level, which makes the triangle and noise quieter as games did.

Like the real chip, the triangle has no volume, and pitch snaps to the chip's 11-bit timer, so notes are a little off.

## Prerequisites

To build and test, on Linux x86_64:

- A C compiler as `cc`, Python 3, git, curl, tar with xz, sha256sum
  (Ubuntu: `sudo apt install gcc python3 git curl tar xz-utils coreutils`)
- For the emulator window: ALSA and X11
  (`sudo apt install libasound2t64 libx11-6 libxkbcommon0 libxcursor1 libxrandr2 libxi6`)
- Optional: Pillow (`sudo apt install python3-pil`), for emulator screenshots

To deploy to a real FM-1:

- An M-VAVE FM-1 running the fm1-dock firmware, connected by USB
- [uv](https://docs.astral.sh/uv/) (`curl -LsSf https://astral.sh/uv/install.sh | sh`), which fetches
  Python 3.12 and `python-rtmidi` for the deploy (python-rtmidi has no ready build for newer Python)

## Setup

```sh
./setup.sh
```

It fetches the rest into `deps/`: the [fm1-dock](https://github.com/joakimeriksson/fm1-dock) source, the
[fm1-emu](https://github.com/joakimeriksson/fm1-emu) emulator and the fm1-dock firmware package (checked against its
published checksums). It also installs JieLi's toolchain, the compiler for the FM-1's chip, to `~/.jieli/toolchain`.
Run it again after changing a version at its top; what is already there is kept.

## Build and test


```sh
./test.sh
```

This checks the engine natively, builds `deps/fm1-dock/build/modules/nes.dock`, and runs the module in fm1-emu.

## Install

Deploy the built module to an FM-1 that runs fm1-dock:

```sh
uv run --python 3.12 --with python-rtmidi deps/fm1-dock/tools/dock.py deploy deps/fm1-dock/build/modules/nes.dock
```

