#!/bin/bash
# development aid: the Linux build under X11 with real key presses sent by xdotool, the window grabbed by ImageMagick
src="$(cd "$(dirname "$0")/.." && pwd)"
b="$HOME/twothrones-linux/out/build/linux"
printf "display_mode = 'windowed'\nwidth = 640\nheight = 480\nvsync = false\nskip_logos = true\n" > "$b/settings.toml"
rm -rf /tmp/keys; mkdir -p /tmp/keys
cd "$b"; rm -rf logs
SDL_VIDEODRIVER=x11 XBE_LOG_INFO=1 timeout -s TERM 200 ./TwoThrones --game "$src/assets" > /tmp/run.out 2>&1 &
sleep 2; pid=$(pgrep -n -x TwoThrones)
for i in $(seq 150); do w=$(xdotool search --pid "$pid" --name "^Prince of Persia: The Two Thrones$" 2>/dev/null | head -1); [ -n "$w" ] && break; sleep 1; done
echo "window: $w after $i s (pid $pid)"; [ -z "$w" ] && { kill $pid; exit 1; }; sleep 25
xdotool windowfocus "$w" 2>&1 | head -2; sleep 1
xdotool key --window "$w" F1; sleep 3
import -window "$w" /tmp/keys/k0.png
xdotool key --window "$w" F1; sleep 2
xdotool keydown --window "$w" Return; sleep 3; xdotool keyup --window "$w" Return; sleep 8
import -window "$w" /tmp/keys/k1.png
xdotool keydown --window "$w" Down; sleep 2; xdotool keyup --window "$w" Down; sleep 3
import -window "$w" /tmp/keys/k2.png
xdotool windowquit "$w" 2>/dev/null; sleep 8
[ -d /proc/$pid ] && echo "still running after close" || echo "closed with the window"
kill -TERM $pid 2>/dev/null; wait
mkdir -p "$src/analysis/shots"; cp /tmp/keys/*.png "$src/analysis/shots/"
grep "TEMP\|window:\|Exit\|signal" logs/*.log | tail -30 | cut -c1-200
