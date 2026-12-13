#!/bin/bash
# development aid: linux_run.sh in a 640x480 window with an input script, then the captured frames as PNG in /tmp/shots
# usage: linux_shot.sh <seconds> <script file, relative to the project>
src="$(cd "$(dirname "$0")/.." && pwd)"
b="$HOME/twothrones-linux/out/build/linux"
printf "display_mode = 'windowed'\nwidth = 640\nheight = 480\nrender_percent = 100\nvsync = false\nskip_logos = true\nskip_story_intro = true\n" > "$b/settings.toml"
rm -rf /tmp/cap /tmp/shots; mkdir -p /tmp/shots
export XBE_LOG_INFO=1 XBE_CAPTURE_DIR=/tmp/cap XBE_PERF=1 POP3_INPUT_SCRIPT="$src/$2"
LINES_SHOWN=0 bash "$src/tools/linux_run.sh" "$1"
grep -E "pace:|rror|fail|signal|freeze|left out|not " "$b"/logs/*.log | cut -c1-220 | awk '{k=$0; sub(/^\[[^]]*\] /,"",k); gsub(/[0-9.]+/,"N",k); if(!s[k]++) print}' | head -40
i=0
for d in /tmp/cap/*/; do
  f=$(ls "$d" | grep -i -E "present|final|back" | head -1); [ -z "$f" ] && f=$(ls -S "$d" | grep bmp | head -1)
  ls "$d" | head -3 | tr '\n' ' '; echo "($(ls "$d" | wc -l) files) -> $f"
  [ -n "$f" ] && cp "$d$f" "/tmp/shots/s$i.bmp"
  i=$((i+1))
done
mkdir -p "$src/analysis/shots"; cp /tmp/shots/*.bmp "$src/analysis/shots/" 2>/dev/null; ls /tmp/shots
