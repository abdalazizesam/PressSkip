#!/bin/sh
# Needs: gcc-mingw-w64-i686. ViGEm files come from the vgamepad 0.2.0 package on PyPI.
set -e
cd "$(dirname "$0")"
i686-w64-mingw32-windres ${RC:-app.rc} -O coff -o app.o
i686-w64-mingw32-gcc -O2 -s -Wall -Wextra -Wno-cast-function-type -municode -mwindows -static main.c app.o -o ${OUT:-PressSkip.exe} -lwintrust -ladvapi32 -lshell32
