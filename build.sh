#!/bin/bash
# Builds the Linux version from source: the game's code is recompiled from your own copy in assets/.
# Needs clang, lld, cmake 3.25+, ninja, git and python3, and the development files SDL builds against
# (on Debian/Ubuntu: libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev
#  libxkbcommon-dev libwayland-dev wayland-protocols libpulse-dev libasound2-dev libpipewire-0.3-dev libudev-dev
#  libdbus-1-dev libvulkan-dev).
set -e
cd "$(dirname "$0")"
SDK_COMMIT=4a07436b

if [ ! -f assets/default.xbe ]; then
    echo "Put your own copy of the game in the assets folder first (default.xbe at its top):"
    echo "    python3 -I tools/xiso_extract.py \"<your game>.iso\" extract assets"
    exit 1
fi
missing=""
for tool in clang++ ld.lld cmake ninja git python3; do
    command -v "$tool" > /dev/null || missing="$missing $tool"
done
if [ -n "$missing" ]; then
    echo "Missing tools:$missing"
    exit 1
fi

if [ ! -f sdk/cmake/XbeRecomp.cmake ]; then
    echo "[1/3] SDK"
    git clone https://github.com/TGP482/XboxXBERecomp sdk
    git -C sdk checkout -q "$SDK_COMMIT"
    git -C sdk apply --whitespace=nowarn ../patches/xboxxberecomp-pop3.patch
fi

echo "[2/3] Configure"
cmake --preset linux > /dev/null
echo "[3/3] Build (the first one takes several minutes)"
cmake --build out/build/linux
echo
echo "Done: out/build/linux/TwoThrones"
