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

## Prerequisites

To build and test, on Linux x86_64:

- A C compiler as `cc`, such as gcc (`sudo apt install gcc`)
- Python 3
- git, curl, and tar with xz support
- JieLi's toolchain, the compiler for the FM-1's chip (setup below)
- In `deps/`: the [fm1-dock](https://github.com/joakimeriksson/fm1-dock) source, the [fm1-emu](https://github.com/joakimeriksson/fm1-emu)
  emulator 0.5.1 and the fm1-dock 1.0.0 firmware package (setup below)
- Optional: Pillow (`sudo apt install python3-pil`), for emulator screenshots

To deploy to a real FM-1:

- An M-VAVE FM-1 running the fm1-dock firmware, connected by USB
- [uv](https://docs.astral.sh/uv/) (`curl -LsSf https://astral.sh/uv/install.sh | sh`), which fetches `python-rtmidi`
  for the deploy

## Setup

Once per machine:

```sh
mkdir -p deps && cd deps
git clone --depth 1 https://github.com/joakimeriksson/fm1-dock
mkdir fm1-emu && curl -fsSL https://github.com/joakimeriksson/fm1-emu/releases/download/v0.5.1/fm1-emu-0.5.1-linux-x86_64.tar.gz | tar -xz -C fm1-emu
curl -fsSLO https://github.com/joakimeriksson/fm1-dock/releases/download/v1.0.0/fm1-dock-1.0.0.fwsc
curl -fsSL https://github.com/joakimeriksson/fm1-dock/releases/download/v1.0.0/SHA256SUMS | grep '/fm1-dock-1.0.0.fwsc$' | sed 's| build/| |' | sha256sum -c
sh fm1-dock/tools/get_toolchain.sh             # JieLi's toolchain, to ~/.jieli/toolchain
```

## Build and test


```sh
./test.sh
```

This checks the engine natively, builds `deps/fm1-dock/build/modules/nes.dock`, and runs the module in fm1-emu.

## Install

Deploy the built module to an FM-1 that runs fm1-dock:

```sh
uv run --with python-rtmidi deps/fm1-dock/tools/dock.py deploy deps/fm1-dock/build/modules/nes.dock
```

