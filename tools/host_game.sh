#!/bin/bash
# frank-wolf3d — the game on this machine, without a board or a window: its
# frames as PNGs, a hash of each, its sound as a WAV.
#
#   ROOT=/path/to/card tools/host_game.sh OUT_DIR SECONDS [GAME] [MISSION] [PNG_EVERY_MS] [KEYS]
#
# ROOT holds wolf3d/ with the game's files; it writes its config there.
# DRAW=file.cpp takes another wl_draw.cpp (to compare the frames' hashes).
# SPDX-License-Identifier: GPL-2.0-or-later
set -e
cd "$(dirname "$0")/.."
OUT=$1; SECS=$2
mkdir -p "$OUT"
find "$OUT" -name "f[0-9]*.p[np][gm]" -delete
DRAW=${DRAW:-src/wolf3d/wl_draw.cpp}
SRC=$(ls src/wolf3d/*.cpp | grep -v wl_draw.cpp)
DEFS="-DPROJECT_NAME=\"wolf\" -DPROJECT_VERSION=\"0\" -DPROJECT_STRING=\"wolf\" -DPROJECT_LOWERNAME=\"frank\" -DARTSEXTERN -DDEBUGKEYS -DDEMOSEXTERN -DPLAYDEMOLIKEORIGINAL
 -DEMU8950_NO_WAVE_TABLE_MAP=1 -DEMU8950_NO_TLL=1 -DEMU8950_NO_FLOAT=1 -DEMU8950_NO_TIMER=1 -DEMU8950_NO_TEST_FLAG=1 -DEMU8950_SIMPLER_NOISE=1
 -DEMU8950_SHORT_NOISE_UPDATE_CHECK=1 -DEMU8950_LINEAR_SKIP=1 -DEMU8950_LINEAR_END_OF_NOTE_OPTIMIZATION=1 -DEMU8950_NO_PERCUSSION_MODE=1
 -DEMU8950_LINEAR=1 -DEMU8950_ASM=0 -DEMU8950_SLOT_RENDER=1 -DEMU8950_NO_RATECONV=1 -DUSE_EMU8950_OPL=1 -DPICO_ON_DEVICE=0 -DHOST_GAME"
INC="-Itools/host_game -Isrc -Isrc/sdl -Isrc/wolf3d -Isrc/opl"
SAN=${SAN--fsanitize=address,undefined -fno-sanitize-recover=bounds}
cc -c -O2 -g -w $SAN $DEFS $INC src/opl/emu8950.c -o "$OUT/emu8950.o"
c++ -std=c++17 -O2 -g -w -fwrapv $SAN $DEFS "-DWOLF_ROOT=\"$ROOT\"" $INC $SRC "$DRAW" src/wolf_input.cpp src/wolf_sound.cpp src/wolf_glue.cpp \
    src/opl/slot_render.cpp tools/host_game/main.cpp "$OUT/emu8950.o" -o "$OUT/host_game"
"$OUT/host_game" "${3:-wl6}" "${4:-0}" "$SECS" "$OUT" "${5:-0}" "$6"
python3 - "$OUT" <<'PY'
import glob, os, sys
from PIL import Image
for p in glob.glob(os.path.join(sys.argv[1], "*.ppm")):
    Image.open(p).save(p[:-4] + ".png")
    os.remove(p)
PY
