#!/usr/bin/env bash
# Builds BuildingPanicDX.exe (single self-contained Windows executable).
#
# Requirements (Linux, WSL or MSYS2):
#   - llvm-mingw (i686 target): https://github.com/mstorsjo/llvm-mingw
#   - SDL2 development files for MinGW (SDL2-devel-2.x-mingw): https://github.com/libsdl-org/SDL/releases
#   - python3
#   - the original game files in ./original/ (see original/README.txt)
#
# Usage:
#   LLVM_MINGW=/path/to/llvm-mingw SDL2_MINGW=/path/to/SDL2-2.x/i686-w64-mingw32 ./build.sh
#   ./build.sh test     -> developer build (replay/test tools, log next to the exe)
#
# Output: build/BuildingPanicDX.exe
set -e
cd "$(dirname "$0")"
RACINE=$(pwd)
T=${LLVM_MINGW:?Set LLVM_MINGW to your llvm-mingw folder}/bin
S=${SDL2_MINGW:?Set SDL2_MINGW to the i686-w64-mingw32 folder of SDL2-devel-mingw}
for f in BPANIC.EXE BPBGM01.MID BPBGM02.MID BPBGM03.MID BPBGM04.MID BPBGM05.MID BPBGM06.MID BPBGM07.MID; do
  [ -f "original/$f" ] || { echo "Missing original/$f (see original/README.txt)"; exit 1; }
done
OPT="-DBP_FINAL"; [ "$1" = "test" ] && OPT=""
mkdir -p build
cd src
SRC="main.c ddraw_soft.c render.c midi.c pads.c game_engine.c sprites.c scene.c director.c mainloop.c resources.c joueurs.c ouvriers.c ouvriers_actions.c ennemis2.c objets.c niveau.c partie.c mondes.c niveaux_objets.c niveaux_speciaux.c ecrans.c panneaux.c physique.c noyau.c decors.c compteurs.c ressources.c multimedia.c sauvegarde.c entrees.c rejeu.c reseau.c interface.c"
"$T/i686-w64-mingw32-windres" exe.rc -O coff -o ../build/exe_res.o
lier() {   # $1 = load address (fixed: no ASLR, no relocations)
  "$T/i686-w64-mingw32-gcc" -O2 -Wall -Wno-unused-function -DBP_AUTONOME $OPT -mwindows $SRC autonome.c reserve.S musiques.S ../build/exe_res.o \
    -I"$S/include/SDL2" -L"$S/lib" \
    -Wl,--image-base=$1 -Wl,--disable-dynamicbase -Wl,-Xlink=-fixed -Wl,-Bstatic -lSDL2 -Wl,-Bdynamic -ldsound -lsetupapi -lhid -lwinmm -limm32 -lversion -lole32 -loleaut32 -lgdi32 -luser32 -lshell32 -luuid -ladvapi32 -lws2_32 -static-libgcc -s \
    -o ../build/BuildingPanic_code.exe 2>&1 | grep -E "error|warning" | grep -v "format\|g_thread" | head -30 || true
}
debut_reserve() { "$T/llvm-readobj" --sections ../build/BuildingPanic_code.exe | grep -A3 "Name: .bpjeu" | grep VirtualAddress | grep -o '0x[0-9A-F]*'; }
# The original game is loaded at 0x400000: the new code is placed so that its reserved area
# (section .bpjeu, reserve.S) starts just below it. First link to find that area, then the real one.
lier 0x100000
R=$(debut_reserve)
BASE=$(python3 -c "print(hex(((0x400000 - $R) // 0x10000) * 0x10000))")
lier $BASE
python3 - "$BASE" "$(debut_reserve)" <<'P'
import sys
b, r = int(sys.argv[1], 16), int(sys.argv[2], 16); a = b + r
ok = 0x10000 <= b and a <= 0x400000 and a + 0x900000 >= 0x8A6000
print('Load address %#x, reserved area %#x - %#x: %s' % (b, a, a + 0x900000, 'OK' if ok else 'BAD PLACEMENT'))
sys.exit(0 if ok else 1)
P
# final exe = new code + original BPANIC.EXE appended + "BPANIC01" signature + size
python3 - <<'P'
import struct
code = open('../build/BuildingPanic_code.exe', 'rb').read(); jeu = open('../original/BPANIC.EXE', 'rb').read()
open('../build/BuildingPanicDX.exe', 'wb').write(code + jeu + b'BPANIC01' + struct.pack('<I', len(jeu)))
P
rm -f ../build/BuildingPanic_code.exe ../build/exe_res.o
ls -l ../build/BuildingPanicDX.exe
