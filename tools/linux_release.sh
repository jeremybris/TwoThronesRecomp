#!/bin/bash
# Builds the Linux release package: tools/linux_release.sh <version>
# The build runs inside an Ubuntu 24.04 root (made once with debootstrap, as root), so the executables ask for no
# newer C library than glibc 2.39. No game code goes in the package: the first start builds it from the player's copy.
set -e
version="$1"
[ -n "$version" ] || { echo "Usage: tools/linux_release.sh <version>"; exit 1; }
src="$(cd "$(dirname "$0")/.." && pwd)"
root="${LINUX_RELEASE_ROOT:-$HOME/noble-root}"
name="TwoThrones-v$version-Linux-x64"

if [ ! -x "$root/usr/bin/clang++" ]; then
    echo "[1/4] Ubuntu 24.04 build root in $root"
    debootstrap --variant=minbase --components=main,universe noble "$root" http://archive.ubuntu.com/ubuntu > /tmp/debootstrap.log
    chroot "$root" /bin/sh -c 'export DEBIAN_FRONTEND=noninteractive; apt-get update -qq && apt-get install -y -qq --no-install-recommends \
        ca-certificates clang lld cmake ninja-build git python3 pkg-config make libstdc++-13-dev \
        libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxtst-dev libxkbcommon-dev \
        libwayland-dev wayland-protocols libdecor-0-dev libpulse-dev libasound2-dev libpipewire-0.3-dev libudev-dev \
        libdbus-1-dev libibus-1.0-dev libvulkan-dev libegl-dev libgl-dev libgbm-dev libdrm-dev' > /tmp/apt.log 2>&1
fi

echo "[2/4] Sources"
mkdir -p "$root/build"
rsync -a --delete --exclude /out --exclude /generated --exclude /assets --exclude '/*.zip' --exclude '/*.tar.gz' --exclude /.git \
    --exclude /sdk/.git --exclude /analysis/shots --exclude '/*.dll' --exclude '/*.exe' --exclude /compiler "$src/" "$root/build/"
mkdir -p "$root/build/assets"
cp "$src/assets/default.xbe" "$root/build/assets/"
echo "$version" > "$root/build/version.txt"

echo "[3/4] Build"
for d in proc dev; do mountpoint -q "$root/$d" || mount --bind /$d "$root/$d"; done
trap 'umount "$root/proc" "$root/dev" 2>/dev/null' EXIT
chroot "$root" /bin/sh -c 'cd /build && cmake --preset linux > /tmp/configure.log 2>&1 && cmake --build out/build/linux > /tmp/build.log 2>&1' \
    || { tail -30 "$root/tmp/build.log" "$root/tmp/configure.log"; exit 1; }

echo "[4/4] Package"
out="$root/build/out/build/linux"
stage="/tmp/$name"
rm -rf "$stage"; mkdir -p "$stage/assets" "$stage/compiler"
cp "$out/TwoThrones" "$out/libdxcompiler.so" "$out/libdxil.so" "$stage/"
cp -r "$out/compiler/xbe_recomp" "$out/compiler/config" "$out/compiler/include" "$out/compiler/xdk" "$stage/compiler/"
# recomplauncher.json at the top of the package, beside the executable, as in the Windows zip: RecompLauncher reads it there
cp "$src/README.md" "$src/LICENSE" "$src/sdk/THIRD_PARTY.txt" "$src/recomplauncher.json" "$stage/"
cp -r "$src/mods" "$stage/"  # for the menu's Mods page
strip "$stage/TwoThrones" "$stage/compiler/xbe_recomp"
tar -C "$stage" -czf "$src/$name.tar.gz" .
ls -la "$src/$name.tar.gz"
for f in TwoThrones compiler/xbe_recomp; do echo "$f needs $(objdump -T "$stage/$f" | grep -o 'GLIBC_[0-9.]*' | sort -V | tail -1)"; done
