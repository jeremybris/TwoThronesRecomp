#!/bin/bash
# Windows + WSL development aid: copies the project from the Windows side to a folder inside WSL (the build is
# many times faster there than on /mnt/c) and builds the Linux preset.
#   wsl -e bash tools/linux_sync.sh [build dir, default ~/twothrones-linux] [ninja target]
set -e
src="$(cd "$(dirname "$0")/.." && pwd)"
dst="${1:-$HOME/twothrones-linux}"
mkdir -p "$dst/assets"
rsync -a --delete --exclude /out --exclude /generated --exclude /assets --exclude '/*.zip' --exclude /.git \
    --exclude /sdk/.git --exclude /analysis/shots --exclude '/*.dll' --exclude '/*.exe' --exclude /compiler "$src/" "$dst/"
# the xbe the code is recompiled from; the game itself stays on the Windows side
cp -u "$src/assets/default.xbe" "$dst/assets/default.xbe"
cd "$dst"
[ -f out/build/linux/build.ninja ] || cmake --preset linux
cmake --build out/build/linux ${2:+--target $2}
