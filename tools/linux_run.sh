#!/bin/bash
# development aid: run the Linux build from WSL for a number of seconds against the Windows side's game files
# usage: linux_run.sh <seconds> [extra arguments]; environment passes through
src="$(cd "$(dirname "$0")/.." && pwd)"
cd "$HOME/twothrones-linux/out/build/linux" || exit 1
secs="${1:-30}"; shift
rm -rf logs
timeout -s INT "$secs" ./TwoThrones --game "$src/assets" "$@" > /tmp/run.out 2>&1
echo "exit: $?"
tail -5 /tmp/run.out | cut -c1-300
for f in logs/*.log; do echo "== $f"; cut -c1-260 "$f" | head -${LINES_SHOWN:-70}; done
