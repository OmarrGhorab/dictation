#!/usr/bin/env bash
# Usage: packaging/macos/package.sh PROGRAM VERSION OUTPUT.dmg
set -euo pipefail

program=$1
version=$2
output=$3
root="$(cd "$(dirname "$0")/../.." && pwd)"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
contents="$work/image/Dictation.app/Contents"
mkdir -p "$contents/MacOS" "$contents/Resources" "$(dirname "$output")"
install -m 755 "$program" "$contents/MacOS/dictation"
if [ -d "$root/app/assets" ]; then cp -R "$root/app/assets" "$contents/Resources/assets"; fi
sed "s/@VERSION@/$version/g" "$root/packaging/macos/Info.plist" > "$contents/Info.plist"
plutil -lint "$contents/Info.plist"

icons="$work/icon.iconset"
mkdir "$icons"
for size in 16 32 128 256 512; do
  sips -z $size $size "$root/packaging/icon.png" --out "$icons/icon_${size}x${size}.png" > /dev/null
  double=$((size * 2))
  sips -z $double $double "$root/packaging/icon.png" --out "$icons/icon_${size}x${size}@2x.png" > /dev/null
done
iconutil -c icns "$icons" -o "$contents/Resources/icon.icns"

# A signature with no identity. Apple Silicon refuses to run a program with none at all, but
# macOS still warns people who download this until it is signed with a Developer ID.
codesign --force --sign - "$work/image/Dictation.app"
codesign --verify --strict "$work/image/Dictation.app"

ln -s /Applications "$work/image/Applications"
# macOS looks through a new disk by itself, and while it does, the disk can't be let go: "Resource busy".
made=""
for wait in 2 5 10 20 0; do
  if hdiutil create -volname Dictation -srcfolder "$work/image" -format UDZO -ov "$output"; then made=1; break; fi
  sleep "$wait"
done
[ -n "$made" ] || { echo "The disk image could not be made." >&2; exit 1; }
