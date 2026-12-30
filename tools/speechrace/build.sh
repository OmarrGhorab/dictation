#!/usr/bin/env bash
# Builds the speech race and puts it in dist/speech-race with the four models it compares. Works on Windows and Linux.
set -euo pipefail
cd "$(dirname "$0")"
here=$PWD
out=$here/../../dist/speech-race
work=${RACE_WORK:-$(mktemp -d)}
tiny=c2e03f26442ab2e4b9e14c3919a85eede2f86d84 # the same version as scripts/build-tinyasr.sh
sherpa=https://github.com/k2-fsa/sherpa-onnx/releases/download

case "$(uname -s)" in
  Linux) kit=sherpa-onnx-v2.0.4-linux-x64-shared-no-tts kit_sum=cfcec5d93bf52bd3d4653fe766a6cf6018ca2986563a4245617b9353c1eb1327 ;;
  MINGW* | MSYS*) kit=sherpa-onnx-v2.0.4-win-x64-shared-MD-Release-no-tts kit_sum=1499cb2ef70798fec2cd9061ef7d632b4cd437bb6505d253d19f8fa4156bba24 ;;
  *) echo "The speech race has no build for $(uname -s)" >&2; exit 1 ;;
esac

# fetch <address> <file> <sha256>
fetch() {
  [ -f "$work/$2" ] || curl -fsSL --retry 3 "$1" -o "$work/$2"
  echo "$3  $work/$2" | sha256sum -c -
}

fetch "$sherpa/v2.0.4/$kit.tar.bz2" kit.tar.bz2 "$kit_sum"
fetch "$sherpa/asr-models/sherpa-onnx-streaming-zipformer-en-20M-2023-02-17.tar.bz2" 20m.tar.bz2 9c559283e8498d3fe95913c79ca1cb454bb26281ac2b102b41306c7d752765d9
fetch "$sherpa/asr-models/sherpa-onnx-streaming-zipformer-en-kroko-2025-08-06.tar.bz2" kroko.tar.bz2 c8676e5ff9ac2a85296e53ee0fd4d5fb1db6770e7a7647166eeafe349ade6834
fetch "$sherpa/asr-models/sherpa-onnx-nemo-streaming-fast-conformer-transducer-en-80ms-int8.tar.bz2" fast.tar.bz2 7bd33a914e93370a1ba9c2066d9e841bdcad8613fa2a00537c1ae15d851a14d8
fetch "https://raw.githubusercontent.com/dkaraush/tinyasr/$tiny/models/en-ru-uk.tzf.gz" en.tzf.gz 5215d4e6c90b9c119f1267862d83833ba5b6ea9c28c5df4ebefe4265e26f2f53
for name in kit 20m kroko fast; do
  mkdir -p "$work/$name"
  tar -xjf "$work/$name.tar.bz2" -C "$work/$name" --strip-components 1
done

# TinyASR, with one addition: how often it looks again can be set. The app's own copy stays as it is.
src=$work/tinyasr
if [ ! -d "$src" ]; then
  git init -q "$src"
  git -C "$src" remote add origin https://github.com/dkaraush/tinyasr
  git -C "$src" config core.autocrlf false
  git -C "$src" sparse-checkout set --no-cone '/*' '!/models' '!/web'
  git -C "$src" fetch -q --depth 1 --filter=blob:none origin "$tiny"
  git -C "$src" -c advice.detachedHead=false checkout -q FETCH_HEAD
  git -C "$src" apply --ignore-whitespace "$here/../../scripts/tinyasr-refresh.patch"
fi
(cd "$src" && cargo build --release --features c-api)

rm -rf "$out"
mkdir -p "$out"/models/{tinyasr,zipformer-20m,zipformer-kroko,fastconformer-80ms}
gunzip -c "$work/en.tzf.gz" > "$out/models/tinyasr/en.tzf"
cp ../../app/assets/speech/silero_vad.onnx "$out/models/tinyasr/"
for part in encoder decoder joiner; do
  kind=.int8
  [ $part = decoder ] && kind= # the mix the maker's own examples use
  cp "$work/20m/$part-epoch-99-avg-1$kind.onnx" "$out/models/zipformer-20m/$part.onnx"
  cp "$work/kroko/$part.onnx" "$out/models/zipformer-kroko/$part.onnx"
  cp "$work/fast/$part.int8.onnx" "$out/models/fastconformer-80ms/$part.onnx"
done
cp "$work/20m/tokens.txt" "$out/models/zipformer-20m/"
cp "$work/kroko/tokens.txt" "$out/models/zipformer-kroko/"
cp "$work/fast/tokens.txt" "$out/models/fastconformer-80ms/"
cp READ-ME-FIRST.txt "$out/"

flags=(-std=c11 -O2 -Wall -Wextra -Wshadow -Werror "-I$work/kit/include" "-I$src/include")
if [ "${kit#*win}" != "$kit" ]; then
  # clang asks for the static C library even here, and Rust uses the shared one: leave the static one out.
  clang "${flags[@]}" -D_CRT_SECURE_NO_WARNINGS -fms-runtime-lib=dll ./*.c \
    "$src/target/release/tinyasr.lib" "$work/kit/lib/sherpa-onnx-c-api.lib" \
    -lole32 -ladvapi32 -lntdll -luserenv -lws2_32 -lsynchronization \
    -Xlinker -nodefaultlib:libcmt -o "$out/speech-race.exe"
  cp "$work"/kit/lib/{sherpa-onnx-c-api,onnxruntime}.dll "$out/"
  # The Visual C++ files those need, in case this PC doesn't have them.
  redist=$(cygpath -u "$(MSYS_NO_PATHCONV=1 "$(cygpath -u "${PROGRAMFILES_X86:-C:\\Program Files (x86)}")/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -find 'VC\Redist\MSVC\*\x64\Microsoft.VC14*.CRT\msvcp140.dll' | tr -d '\r' | tail -1)")
  cp "$(dirname "$redist")"/{msvcp140,msvcp140_1,vcruntime140,vcruntime140_1}.dll "$out/"
else
  cc "${flags[@]}" -D_GNU_SOURCE ./*.c "$src/target/release/libtinyasr.a" "-L$work/kit/lib" -lsherpa-onnx-c-api \
    "-Wl,-rpath,\$ORIGIN" -lm -lpthread -ldl -o "$out/speech-race"
  cp "$work"/kit/lib/lib{sherpa-onnx-c-api,onnxruntime}.so "$out/"
fi
echo "Built $out"
