#!/bin/bash
# development aid: sync, build the executable past errors, and list the errors (see linux_sync.sh)
src="$(cd "$(dirname "$0")/.." && pwd)"
dst="${1:-$HOME/twothrones-linux}"
rsync -a --delete --exclude /out --exclude /generated --exclude /assets --exclude '/*.zip' --exclude /.git \
    --exclude /sdk/.git --exclude /analysis/shots --exclude '/*.dll' --exclude '/*.exe' --exclude /compiler "$src/" "$dst/"
cd "$dst"
cmake --build out/build/linux --target TwoThrones -- -k 0 > /tmp/b.log 2>&1
echo "failed: $(grep -c '^FAILED' /tmp/b.log)"
grep -E "error:|undefined symbol|CMake Error" /tmp/b.log | sed "s|$dst/||" | grep -E "${2:-.}" | cut -c1-${3:-210} | awk '!seen[$0]++' | head -${4:-60}
tail -2 /tmp/b.log | cut -c1-200
