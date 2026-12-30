#!/usr/bin/env bash
# Builds the TinyASR speech library for this system into app/vendor and control/vendor, where the two programs link it.
# It gets one small addition, tinyasr-refresh.patch: a program may say how often it looks again. Until one does, nothing changes.
# On a Mac the result holds both Apple Silicon and Intel code. Does nothing if it is already built.
set -euo pipefail

commit=c2e03f26442ab2e4b9e14c3919a85eede2f86d84

cd "$(dirname "$0")/.."
vendors=(app/vendor control/vendor)
patch=$PWD/scripts/tinyasr-refresh.patch
version="$commit $(git hash-object --no-filters "$patch")"
case "$(uname -s)" in
  Linux) system=linux; lib=libtinyasr.a; targets=(x86_64-unknown-linux-gnu) ;;
  Darwin) system=macos; lib=libtinyasr.a; targets=(aarch64-apple-darwin x86_64-apple-darwin) ;;
  MINGW* | MSYS* | CYGWIN*) system=windows; lib=tinyasr.lib; targets=(x86_64-pc-windows-msvc) ;;
  *) echo "TinyASR has no build here for $(uname -s)" >&2; exit 1 ;;
esac

built=yes
for vendor in "${vendors[@]}"; do
  out="$vendor/lib/$system"
  [ -f "$out/$lib" ] && [ -f "$vendor/include/tinyasr.h" ] && [ "$(cat "$out/commit" 2>/dev/null)" = "$version" ] || built=no
done
if [ $built = yes ]; then
  echo "TinyASR $commit is already built"
  exit 0
fi

# The repository also holds 1.3 GB of language packs, so fetch only the code.
src=$(mktemp -d)
trap 'rm -rf "$src"' EXIT
git init -q "$src"
git -C "$src" remote add origin https://github.com/dkaraush/tinyasr
git -C "$src" sparse-checkout set --no-cone '/*' '!/models' '!/web'
git -C "$src" fetch -q --depth 1 --filter=blob:none origin "$commit"
git -C "$src" config core.autocrlf false
git -C "$src" -c advice.detachedHead=false checkout -q FETCH_HEAD
git -C "$src" apply --ignore-whitespace "$patch"

# The oldest macOS that Blood supports.
export MACOSX_DEPLOYMENT_TARGET=15.0
libs=()
for target in "${targets[@]}"; do
  rustup target add "$target"
  (cd "$src" && cargo build --release --features c-api --target "$target")
  libs+=("$src/target/$target/release/$lib")
done

for vendor in "${vendors[@]}"; do
  out="$vendor/lib/$system"
  mkdir -p "$out" "$vendor/include"
  if [ "$system" = macos ]; then
    lipo -create "${libs[@]}" -output "$out/$lib"
  else
    cp "${libs[0]}" "$out/$lib"
  fi
  cp "$src/include/tinyasr.h" "$vendor/include/"
  echo "$version" > "$out/commit"
  echo "Built $out/$lib"
done
