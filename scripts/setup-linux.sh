#!/usr/bin/env bash
# Installs what Blood's `ui` library needs on Ubuntu 24.04: Clang 19, desktop headers and wgpu-native.
set -euo pipefail

wgpu_version=v29.0.0.0
wgpu_sha256=cf614af80f23c6364a13f6569e7ae4ca7367ebf6062e3d3d6e80e205264636b4

sudo apt-get update -qq
sudo apt-get install -y -qq clang-19 lld-19 \
  libwayland-dev libxcb1-dev libxcb-randr0-dev libxkbcommon-dev \
  libfreetype-dev libharfbuzz-dev libfontconfig-dev libdbus-1-dev libpulse-dev libx11-dev \
  libvulkan1 mesa-vulkan-drivers xvfb unzip

if [ ! -f /usr/local/lib/libwgpu_native.so ]; then
  tmp=$(mktemp -d)
  trap 'rm -rf "$tmp"' EXIT
  curl -fsSL --retry 3 -o "$tmp/wgpu.zip" \
    "https://github.com/gfx-rs/wgpu-native/releases/download/$wgpu_version/wgpu-linux-x86_64-release.zip"
  echo "$wgpu_sha256  $tmp/wgpu.zip" | sha256sum -c -
  unzip -q "$tmp/wgpu.zip" -d "$tmp/wgpu"
  sudo cp -r "$tmp/wgpu/include/." /usr/local/include/
  sudo cp "$tmp/wgpu/lib/libwgpu_native.so" /usr/local/lib/
  sudo ldconfig
fi
