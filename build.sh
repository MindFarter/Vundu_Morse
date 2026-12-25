#!/bin/sh
# Builds Vundu Morse: Meshtastic at a fixed version, plus module/ and patches/.
# Needs git and PlatformIO 6.2.0 or newer. Usage: ./build.sh [-t upload]
set -e
cd "$(dirname "$0")"
MESHTASTIC=566e23b5c997db745a2534d867a797f799ce9bc0
DIR=.meshtastic

if [ ! -d "$DIR/.git" ]; then
    git init -q "$DIR"
    git -C "$DIR" remote add origin https://github.com/meshtastic/firmware.git
fi
if [ "$(git -C "$DIR" rev-parse HEAD 2>/dev/null)" != "$MESHTASTIC" ]; then
    git -C "$DIR" fetch -q --depth 1 origin "$MESHTASTIC"
fi
git -C "$DIR" checkout -qf "$MESHTASTIC"
for p in patches/*.patch; do git -C "$DIR" apply "$PWD/$p"; done
rm -rf "$DIR/src/modules/VunduMorse"
cp -r module "$DIR/src/modules/VunduMorse"

cd "$DIR"
# A separate PlatformIO, if there is one, so an older install is left alone.
OWN="$HOME/.cache/vundu-pio"
if [ -z "$PIO" ] && [ -x "$OWN/venv/bin/pio" ]; then
    PIO="$OWN/venv/bin/pio"
    export PLATFORMIO_CORE_DIR="$OWN/core"
fi
"${PIO:-pio}" run -e m5stack-cardputer-adv "$@"
