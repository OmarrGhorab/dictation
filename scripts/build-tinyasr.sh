#!/usr/bin/env bash
# Builds the TinyASR speech library for this system into app/vendor, where the app links it.
# On a Mac the result holds both Apple Silicon and Intel code. Does nothing if it is already built.
set -euo pipefail

commit=c2e03f26442ab2e4b9e14c3919a85eede2f86d84

cd "$(dirname "$0")/.."
vendor=app/vendor
case "$(uname -s)" in
  Linux) system=linux; lib=libtinyasr.a; targets=(x86_64-unknown-linux-gnu) ;;
  Darwin) system=macos; lib=libtinyasr.a; targets=(aarch64-apple-darwin x86_64-apple-darwin) ;;
  MINGW* | MSYS* | CYGWIN*) system=windows; lib=tinyasr.lib; targets=(x86_64-pc-windows-msvc) ;;
  *) echo "TinyASR has no build here for $(uname -s)" >&2; exit 1 ;;
esac

out="$vendor/lib/$system"
if [ -f "$out/$lib" ] && [ -f "$vendor/include/tinyasr.h" ] && [ "$(cat "$out/commit" 2>/dev/null)" = "$commit" ]; then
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
git -C "$src" -c advice.detachedHead=false checkout -q FETCH_HEAD

# The oldest macOS that Blood supports.
export MACOSX_DEPLOYMENT_TARGET=15.0
built=()
for target in "${targets[@]}"; do
  rustup target add "$target"
  (cd "$src" && cargo build --release --features c-api --target "$target")
  built+=("$src/target/$target/release/$lib")
done

mkdir -p "$out" "$vendor/include"
if [ "$system" = macos ]; then
  lipo -create "${built[@]}" -output "$out/$lib"
else
  cp "${built[0]}" "$out/$lib"
fi
cp "$src/include/tinyasr.h" "$vendor/include/"
echo "$commit" > "$out/commit"
echo "Built $out/$lib"
