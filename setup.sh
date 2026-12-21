#!/bin/sh
# Fetches what ./test.sh needs into deps/ (and JieLi's toolchain into ~/.jieli). Run it again after changing a version
# below: what is already there is kept.
set -e
EMU=0.6.1                                       # https://github.com/joakimeriksson/fm1-emu/releases
DOCK=1.1.3                                      # https://github.com/joakimeriksson/fm1-dock/releases: the source and the host package
cd "$(dirname "$0")"

miss=""
for t in cc python3 git curl tar xz sha256sum; do command -v $t >/dev/null || miss="$miss $t"; done
[ -z "$miss" ] || { echo "missing:$miss (Ubuntu: sudo apt install gcc python3 git curl tar xz-utils coreutils)"; exit 1; }

mkdir -p deps
[ -d deps/fm1-dock ] || git clone -q --depth 1 --branch "v$DOCK" https://github.com/joakimeriksson/fm1-dock deps/fm1-dock
if [ "$(git -C deps/fm1-dock describe --tags --exact-match 2>/dev/null)" != "v$DOCK" ]; then
    git -C deps/fm1-dock fetch -q --depth 1 origin tag "v$DOCK"
    git -C deps/fm1-dock checkout -q -f "v$DOCK"   # -f: deps/ is ours to overwrite (file modes left by other tools)
fi

if ! deps/fm1-emu/fm1-live --version 2>/dev/null | grep -q "fm1-live $EMU "; then
    rm -rf deps/fm1-emu && mkdir deps/fm1-emu
    curl -fsSL "https://github.com/joakimeriksson/fm1-emu/releases/download/v$EMU/fm1-emu-$EMU-linux-x86_64.tar.gz" \
        | tar -xz --strip-components=1 -C deps/fm1-emu
fi

if [ "$(cat deps/fm1-dock.fwsc.version 2>/dev/null)" != "$DOCK" ]; then
    curl -fsSL -o deps/fm1-dock.fwsc.part "https://github.com/joakimeriksson/fm1-dock/releases/download/v$DOCK/fm1-dock-$DOCK.fwsc"
    sum=$(curl -fsSL "https://github.com/joakimeriksson/fm1-dock/releases/download/v$DOCK/SHA256SUMS" \
        | grep "/fm1-dock-$DOCK.fwsc\$" | cut -d' ' -f1)
    echo "$sum  deps/fm1-dock.fwsc.part" | sha256sum -c --quiet
    mv deps/fm1-dock.fwsc.part deps/fm1-dock.fwsc
    echo "$DOCK" > deps/fm1-dock.fwsc.version
fi

[ -d "$HOME/.jieli/toolchain" ] || sh deps/fm1-dock/tools/get_toolchain.sh

echo "ready: ./test.sh"
