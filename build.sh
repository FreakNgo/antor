#!/bin/sh
# Cross-build (Linux) or MinGW-w64 build. Needs: mingw-w64, python3.
set -e
cd "$(dirname "$0")"
CC=${CC:-x86_64-w64-mingw32-gcc}
RC=${RC:-x86_64-w64-mingw32-windres}
mkdir -p build dist
python3 -I tools/gen.py blocklist res/hosts.txt res/extra-domains.txt res/blocklist.bin
$RC -Isrc res/app.rc -O coff -o build/app.res
$CC -Os -s -municode -mwindows -Wall -Wno-unknown-pragmas -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -static -isystem src src/main.c build/app.res -o dist/AntifyBrowser.exe \
    -lgdiplus -lole32 -lshlwapi -lshell32 -ldwmapi -lcomctl32 -lgdi32 -luser32 -luuid
ls -l dist/AntifyBrowser.exe
