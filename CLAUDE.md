# NESTALGIA

A synth module for the M-VAVE FM-1 running the [fm1-dock](https://github.com/joakimeriksson/fm1-dock) firmware. It
plays the NES sound chip (2A03): two pulses, triangle, noise, with the chip's nonlinear mix. Developer docs:
https://joakimeriksson.github.io/fm1-dock/develop.html

## Layout

| Path | What |
|---|---|
| `nes/nes_engine.c/.h` | The DSP. No host dependencies, so it builds with plain `cc` for tests. |
| `nes/nes.c` | The fm1-dock wrapper: presets, knobs, buttons, the screen, `HB_DESC`. |
| `nes/module.cfg` | Module name and version for `hbmod.py`. |
| `tests/nes_host.c` | Native host: scripted notes in, raw 16-bit mono PCM on stdout. |
| `tests/check.py` | Assertions. `native` checks the engine, `emu NES.dock` runs the module in the emulator. |
| `test.sh` | Runs everything. The only command needed after a change. |
| `deps/`, `build/` | Gitignored. See setup. |

## Setup (once per machine; `deps/` is not in git)

```sh
mkdir -p deps && cd deps
git clone --depth 1 https://github.com/joakimeriksson/fm1-dock
# fm1-emu prebuilt, from https://github.com/joakimeriksson/fm1-emu/releases (v0.5.1 used so far):
mkdir fm1-emu && curl -fsSL <fm1-emu-X-linux-x86_64.tar.gz> | tar -xz -C fm1-emu
# the host package, from https://github.com/joakimeriksson/fm1-dock/releases (v1.0.0), check it against SHA256SUMS:
curl -fsSLO <fm1-dock-1.0.0.fwsc>
```

The JieLi toolchain goes to `~/.jieli/toolchain` via `deps/fm1-dock/tools/get_toolchain.sh`. The permission
classifier blocks Claude from running that download: ask the user to run it with `!`.

## Test

```sh
./test.sh
```

Three stages: the engine natively, the build (`deps/fm1-dock/build/modules/nes.dock`), then the module in fm1-emu with
cycle-accurate timing. Without the toolchain only the first stage runs. Expect about 21 native and 12 emulator checks,
worst render load near 4 %.

To see a screen, run the emulator headless and read `panel.png`:

```sh
FM1_LIVE=$PWD/deps/fm1-emu/fm1-emu-0.5.1-linux-x86_64/fm1-live python3 deps/fm1-dock/tools/dock.py emu \
  --fwsc deps/fm1-dock-1.0.0.fwsc --deploy deps/fm1-dock/build/modules/nes.dock --ms 10000 \
  --keys "8000:e6:6,9000:5,9100:5^" --out build/emu/shot
```

`--keys` syntax: `ms:mHEX` raw MIDI, `ms:id` / `ms:id^` button or key down / up (ENV 4, LFO 5, HOME 8, ARP 10, SEL 3,
note keys 14+k), `ms:eN:clicks` encoder (SELECT 0, ALGORITHM 1, KNOB1..4 2..5, PRESETS 6).

Emulator quirks that cost time before:

- The WAV starts about 0.45 s after the script clock. `check.py` corrects with `late`.
- Input is ignored for about 5 s after a fresh `--deploy`. Script events from 8000 ms on.
- Encoder events 30 ms apart get lost. Leave 300 ms between them.

## Play it by hand

```sh
deps/fm1-emu/fm1-emu-0.5.1-linux-x86_64/fm1-live --fwsc deps/fm1-dock-1.0.0.fwsc --flash build/flash.bin --midi all
```

`build/flash.bin` must hold the current module **and** have it selected, or the host boots into SINE. After every
rebuild, with no `fm1-live` window open (it writes the flash back on exit):

```sh
L=$PWD/deps/fm1-emu/fm1-emu-0.5.1-linux-x86_64/fm1-live; D="python3 deps/fm1-dock/tools/dock.py emu --fwsc deps/fm1-dock-1.0.0.fwsc --flash build/flash.bin"
FM1_LIVE=$L $D --deploy deps/fm1-dock/build/modules/nes.dock --ms 7000 --out build/emu/flash
# only for a new flash.bin or after a rename: pick the module (HOME, SELECT +4, SEL), wait for "settings saved"
FM1_LIVE=$L $D --ms 6000 --keys "1500:8,1600:8^,2000:e0:4,2500:3,2600:3^" --out build/emu/pick
```

Verify with a 2 s run on a copy of the flash: the log must show `nes: ready` and `active module 4`.

## Platform rules (fm1-dock)

- Integers only. No `double`, no 64-bit division. 32-bit division is fine.
- `render()` runs in the audio interrupt: 256 stereo frames at 44.1 kHz, **add** into `out`, full scale ±32767.
  No screen, flash or waiting there.
- `note`, `cc`, `ui`, `draw` run in the main loop. Shared state is `volatile` 32-bit words with one writer.
  Note-ons reach render through `ch[].trig`, a counter render compares with its own copy.
- A constant in 0xFFC00000..0xFFCFFFFF fails the build.
- The host only forwards note on/off and CC. Program change and pitch bend need a `midi()` callback (not set).
- Panel keys and MIDI channel 1 both arrive as channel 0.

## Engine

- Parameters are the `NES_*` enum in `nes_engine.h`, with ranges in `NES_LO` / `NES_HI`. **Append new ones at the
  end**: `tests/check.py` passes them by number.
- Pitch is quantised to the chip's 11-bit timer, so notes are slightly off equal temperament on purpose.
- Envelope, arp and sweep step on a 240 Hz tick (60 Hz for sweep), in 4-bit volume steps like game sound drivers.
- The triangle has no volume, as on the chip: it ignores velocity and the envelope. LEVEL still scales it, since
  LEVEL is applied to the whole mix.
- Output passes a 55 Hz high-pass. `lp` starts at the idle triangle's level to avoid a thump at load.
- Comments marked `ponytail:` name known shortcuts (pulse aliasing at high notes, noise decimation).

## Screen

- The host owns rows 0..23. The module draws rows 24..239 in strips, each one canvas of **at most 240 × 64**
  (`cv_begin` clips taller ones silently).
- Text uses the module's own 7 × 7 font (`FONT`, characters space to `Z`; only `% . + -` and alphanumerics are drawn).
  Add glyphs there before using a new character.
- Main page is a control pad. ENV, ARP and LFO buttons open cartridge-style pages and close them again.
  `KNOB[page][4]` maps KNOB1..4 per page; no parameter is on two pages. ALGORITHM (arp chord), SELECT (sweep) and
  PRESETS work on every page.
- Each strip redraws only when its own state hash changes. Add new state to the right hash in `draw()`.
- The four UI directions that were considered: https://claude.ai/artifact/BWx9j5PWYdmf6PrpGNiE4Y (C was built, D is
  the page look).

## Not done

- Nothing is saved across power-off (preset choice, knob edits). The host offers `load` / `save`, 240 bytes.
- Presets (20, table in `nes.c`) and levels were never tuned by ear.
- No DMC channel. Noise ignores arp and sweep.
- Never deployed to a real FM-1. Command: `uv run --with python-rtmidi deps/fm1-dock/tools/dock.py deploy <dock>`.
  Only on the user's request.
- "NES" is a Nintendo trademark; think about the name before publishing to the module catalog.
- Internal names still say `nes` (folder, `nes.dock`, the `nes: ready` log line that `check.py` looks for).
