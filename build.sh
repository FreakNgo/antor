#!/bin/sh
# Cross-build (Linux) or MinGW-w64 build. Needs: mingw-w64, python3.
# Produces dist/AntifyBrowser-Setup.exe (the browser is carried inside it).
set -e
cd "$(dirname "$0")"
CC=${CC:-x86_64-w64-mingw32-gcc}
RC=${RC:-x86_64-w64-mingw32-windres}
FLAGS="-Os -s -municode -mwindows -Wall -Wno-unknown-pragmas -ffunction-sections -fdata-sections -Wl,--gc-sections -static"
mkdir -p build dist
python3 -I tools/gen.py blocklist res/hosts.txt res/extra-domains.txt res/blocklist.bin
$RC -Isrc res/app.rc -O coff -o build/app.res
$CC $FLAGS -isystem src src/main.c build/app.res -o build/AntifyBrowser.exe \
    -lgdiplus -lole32 -lshlwapi -lshell32 -ldwmapi -lcomctl32 -lgdi32 -luser32 -ladvapi32 -luuid -lcomdlg32
$RC -Isrc res/setup.rc -O coff -o build/setup.res
$CC $FLAGS src/setup.c build/setup.res -o dist/AntifyBrowser-Setup.exe \
    -lole32 -lshlwapi -lshell32 -ldwmapi -lgdi32 -luser32 -ladvapi32 -luuid
ls -l build/AntifyBrowser.exe dist/AntifyBrowser-Setup.exe
