#!/usr/bin/env bash
# Usage: packaging/linux/package.sh PROGRAM OUTPUT.AppImage
set -euo pipefail

program=$(realpath "$1")
output=$(realpath -m "$2")
cd "$(dirname "$0")/../.."

tool_url=https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
tool_sha256=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
runtime_url=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
runtime_sha256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
curl -fsSL --retry 3 -o "$work/appimagetool" "$tool_url"
curl -fsSL --retry 3 -o "$work/runtime" "$runtime_url"
echo "$tool_sha256  $work/appimagetool" | sha256sum -c --quiet -
echo "$runtime_sha256  $work/runtime" | sha256sum -c --quiet -
chmod +x "$work/appimagetool"

dir="$work/Dictation.AppDir"
mkdir -p "$dir/usr/bin" "$dir/usr/lib"
install -m 755 "$program" "$dir/usr/bin/dictation"
if [ -d app/assets ]; then cp -r app/assets "$dir/usr/bin/assets"; fi

# Desktops don't all ship these. Everything else the app links is part of any Linux desktop.
for lib in libwgpu_native.so libxkbcommon.so.0 libxcb-randr.so.0; do
  path=$(ldd "$program" | awk -v lib="$lib" '$1 == lib { print $3 }')
  cp -L "$path" "$dir/usr/lib/$lib"
done

install -m 755 packaging/linux/AppRun "$dir/AppRun"
cp packaging/linux/dictation.desktop "$dir/"
cp packaging/icon.png "$dir/dictation.png"
mkdir -p "$(dirname "$output")"
ARCH=x86_64 "$work/appimagetool" --appimage-extract-and-run --no-appstream \
  --runtime-file "$work/runtime" "$dir" "$output"
