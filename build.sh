#!/bin/bash
set -e
TC="$(dirname "$0")/../toolchains/llvm-mingw-20261020-ucrt-ubuntu-22.04-x86_64/bin"
CXX="$TC/x86_64-w64-mingw32-clang++"
RC="$TC/x86_64-w64-mingw32-windres"
cd "$(dirname "$0")"
mkdir -p dist
$CXX -O2 -s -std=c++17 -shared -o dist/MioIme.dll src/mioime.cpp src/mioime.def -lole32 -loleaut32 -luuid -luser32 -lgdi32 -ladvapi32 -lshell32 -static
$RC src/admin.rc -o /tmp/admin.res
$CXX -O2 -s -std=c++17 -mwindows -municode -o dist/MioImeRegister.exe src/register.cpp /tmp/admin.res -lole32 -luser32 -ladvapi32 -static
$CXX -O2 -s -std=c++17 -mwindows -municode -o dist/MioImeSettings.exe src/settings.cpp -lcomdlg32 -lshell32 -luser32 -ladvapi32 -static
ls -lh dist
