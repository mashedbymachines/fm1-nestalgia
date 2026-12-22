# NESTALGIA

A synth module for the M-VAVE FM-1 running the [fm1-dock](https://github.com/joakimeriksson/fm1-dock) firmware. It
plays the NES sound chip (2A03): two pulses, a triangle, noise and the DMC's samples, with the chip's nonlinear mix.

<p align="center"><img src="docs/home.png" width="240" alt="The main screen: the scope, the preset's name, the arp and sweep, the four knobs"></p>

## Features

**The chip's five channels**, as on the NES:

- **Two pulse waves** with the chip's four duty cycles (12.5 %, 25 %, 50 %, 75 %), from thin and nasal to hollow
- **A triangle**: the chip's 4-bit stepped triangle, for bass. It has no volume control, as on the real chip
- **Noise**: 16 pitches, in long (hiss) and short (metallic) mode
- **The DMC**: 1-bit delta samples (kick, snare, timpani), and its level, which makes the triangle and noise quieter
- **The chip's nonlinear mix**: channels push each other down when they play together, as on the console
- **Its tuning**: notes snap to the chip's 11-bit timer, so they are a little off equal temperament

**Ways to play** (KEYS):

| KEYS | The keys play |
|---|---|
| POLY | three notes at once on pulse 1, pulse 2 and the triangle |
| PULSE, TRI, NOISE | one channel |
| UNI | both pulses on one note, detuned against each other, for a fat lead |
| DRUM | a drum kit by note name, on the triangle, noise and DMC (below) |

**The tricks NES game music used**, built in:

- **Arpeggios**: octave, major, minor and fifth chords from one key, up, down or both, at the driver's frame speed
- **START**: each note's first step jumps once, by up to an octave up or down (the coin sound, the octave blip)
- **Pitch sweep**: notes slide up or down, as the chip's sweep unit does (jumps, lasers, toms)
- **Echo**: pulse 2 repeats pulse 1 a little later and softer
- **Duty macros**: the duty moves during the note: LFO, RISE, FALL or BUZZ
- **Vibrato** with a delay, **glide** between notes, and envelopes in the drivers' 4-bit volume steps

**DRUM kit** (KEYS on DRUM, any octave): drums built the way game sound drivers did, a step per 1/60 s frame on the
triangle and noise together, plus the DMC's samples. A drum always plays to its end and cuts off the one before.

| C | C# | D | D# | E | F | F# | G | G# | A | A# | B |
|---|---|---|---|---|---|---|---|---|---|---|---|
| kick | DMC kick | snare | DMC snare | DMC timpani | low tom | closed hat | mid tom | metal hat | high tom | open hat | crash |

**31 presets**:

| Group | Presets |
|---|---|
| Synths | square, thin, PWM, echo, voiced and glide leads, hollow, pluck, bell, brass, fat unison, soft pad, major, minor, fast and octave arps, power fifth |
| Bass | triangle bass, pulse bass |
| Noise and drums | triangle tom, noise hat, noise snare, drum kit, wind |
| Game effects | jump, laser, power up, coin, blip, hurt, explosion |

**Your own sounds**: change a preset, then press SAVE, turn PRESETS to the preset to overwrite, and press SAVE again
(any other button cancels). Saved presets stay over power-off. To get the factory presets back, erase NESTALGIA's
presets in the Presets box on the [fm1-dock page](https://joakimeriksson.github.io/fm1-dock/).

## Controls

| Control | Does |
|---|---|
| PRESETS | picks a preset |
| KNOB1..4 | duty, KEYS, detune (UNI), level (also MIDI CC 74, 71, 73, 72) |
| ALGORITHM | arpeggio chord |
| SELECT | pitch sweep |
| SAVE | saves the sound into a preset (above) |
| ENV | page: attack, decay, sustain, release |
| ARP | page: chord, rate, START, order |
| LFO | page: vibrato depth, rate and delay, duty macro |
| FX | page: pulse 2's own duty, echo, glide, DMC level |

ENV, ARP, LFO and FX open a page; press the same button again to go back. The buttons glow when they can be pressed.

<p align="center">
  <img src="docs/env.png" width="200" alt="ENV page: the envelope's shape">
  <img src="docs/arp.png" width="200" alt="ARP page: the arpeggio as a piano roll">
  <img src="docs/lfo.png" width="200" alt="LFO page: vibrato and the duty macro">
  <img src="docs/fx.png" width="200" alt="FX page: echo, pulse 2's duty, glide, DMC level">
</p>

**MIDI**: channel 1 plays as KEYS says. Channels 2..5 play pulse 2, the triangle, the noise and the DMC on their own,
so with KEYS on PULSE, channels 1..5 are the chip's five channels, as a tracker or a DAW would drive them.

## Install

Download `nes.dock` from the [latest release](https://github.com/mashedbymachines/fm1-nestalgia/releases/latest) and
drop it on Deploy on the [fm1-dock page](https://joakimeriksson.github.io/fm1-dock/). Then hold HOME on the FM-1 and
pick NESTALGIA. Tested on fm1-dock 1.1.3.

To build it yourself, read on.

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

## Deploy your build

Deploy the built module to an FM-1 that runs fm1-dock:

```sh
uv run --python 3.12 --with python-rtmidi deps/fm1-dock/tools/dock.py deploy deps/fm1-dock/build/modules/nes.dock
```

