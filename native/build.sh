#!/bin/sh
# Cross-builds the DLL and test programs with mingw-w64. Output: native/out
set -e
cd "$(dirname "$0")"; mkdir -p out
CXX="${CXX:-x86_64-w64-mingw32-g++}"
FLAGS="-std=c++17 -O2 -Wall -Wextra -mcx16 -ffp-contract=off -D_WIN32_WINNT=0x0A00 -static"
${WINDRES:-x86_64-w64-mingw32-windres} src/version.rc -o out/version.o
# Symbols stay in, so anyone can inspect the DLL.
$CXX $FLAGS -shared src/dllmain.cpp out/version.o src/dinput8.def -o out/dinput8.dll -Wl,--out-implib,out/libdinput8proxy.a -lws2_32 -lbcrypt -lwinmm -liphlpapi -lgdi32 -lgdiplus -lole32 -lshell32 -ladvapi32
$CXX $FLAGS tests/fakegame.cpp -o out/ffxv_s.exe out/libdinput8proxy.a -lgdi32
$CXX $FLAGS -Isrc tests/rules.cpp -o out/rules.exe -lws2_32 -lbcrypt -ladvapi32
$CXX $FLAGS -municode -Isrc tests/preview.cpp out/version.o -o out/preview.exe -lws2_32 -lbcrypt -liphlpapi -lgdi32 -lgdiplus -lole32 -lshell32 -ladvapi32
$CXX $FLAGS -shared tests/fakesteam.cpp -o out/steam_api64.dll
$CXX $FLAGS -DFLAGRUM -municode tests/fakesteam.cpp -o out/Flagrum.exe
