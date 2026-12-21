#!/bin/sh
# The engine on this computer, then the module built (JieLi's toolchain: deps/fm1-dock/tools/get_toolchain.sh)
# and played in fm1-emu. Without the toolchain only the first stage runs.
set -e
cd "$(dirname "$0")"
mkdir -p build
cc -O2 -Wall -Wextra -o build/nes_host tests/nes_host.c nes/nes_engine.c
cc -fsyntax-only -Wall -Wextra -Ideps/fm1-dock/firmware/dock nes/nes.c
python3 tests/check.py native
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
[ -d "$JIELI_TOOLCHAIN" ] || { echo "no toolchain at $JIELI_TOOLCHAIN: build and emulator stages skipped"; exit 0; }
(cd deps/fm1-dock && python3 tools/hbmod.py "$OLDPWD/nes")
python3 tests/check.py emu deps/fm1-dock/build/modules/nes.dock
