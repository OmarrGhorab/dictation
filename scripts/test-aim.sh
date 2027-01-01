#!/usr/bin/env bash
# Checks with real browsers that words land in the text box where dictation started. Windows and macOS only.
# It opens windows and presses keys, so leave the computer alone meanwhile.
# Usage: scripts/test-aim.sh [edge|chrome] [check ...]   Both browsers without a name.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)/aim"
export BLOOD_CC="${BLOOD_CC:-clang}"

case "$(uname -s)" in
Darwin)
  python=python3
  blood build dictation.chords --emit staticlib -o "$out.a"
  clang -std=c23 -fobjc-arc -Wall -Wextra -Werror -O1 tests/aim/macos.m app/platform/native/{mac.m,unix.c} "$out.a" -o "$out" \
    -framework AVFoundation -framework AppKit -framework ApplicationServices -framework AudioToolbox -framework Carbon -framework CoreAudio
  ;;
MINGW* | MSYS*)
  python=python
  out="$out.exe"
  # On Windows Blood makes no static libraries. This one has to lie beside the program.
  blood build dictation.chords --emit cdylib -o "$(cygpath -m "${out%aim.exe}chords.dll")"
  clang -std=c23 -Wall -Werror -O1 tests/aim/windows.c app/platform/native/win.c "$(cygpath -m "${out%aim.exe}chords.lib")" -o "$out" \
    -lole32 -loleaut32 -luser32 -lshell32 -ladvapi32 -lversion -lwinmm -luiautomationcore
  out="$(cygpath -m "$out")"
  ;;
*)
  echo "These checks are for Windows and macOS. X11 doesn't tell apps about text boxes." >&2
  exit 1
  ;;
esac

if [ $# -gt 0 ]; then
  browser="$1"
  shift
  exec "$python" tests/aim/aim_test.py "$out" "$browser" "$@"
fi
failed=0
for browser in edge chrome; do
  echo "In $browser:"
  "$python" tests/aim/aim_test.py "$out" "$browser" || failed=1
done
exit "$failed"
