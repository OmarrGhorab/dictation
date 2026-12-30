#!/usr/bin/env bash
# Puts the files voice control understands English with into a folder. The model is the English, Russian and Ukrainian
# language pack of the dictation app: 33 MB to download, once.
# Usage: scripts/get-english.sh <folder>
set -euo pipefail
to=$1
mkdir -p "$to"
to=$(cd "$to" && pwd)
cd "$(dirname "$0")/.."
commit=c2e03f26442ab2e4b9e14c3919a85eede2f86d84 # the same as in build-tinyasr.sh
sum=5215d4e6c90b9c119f1267862d83833ba5b6ea9c28c5df4ebefe4265e26f2f53
pack=$(mktemp)
trap 'rm -f "$pack"' EXIT
curl -fsSL --retry 3 "https://raw.githubusercontent.com/dkaraush/tinyasr/$commit/models/en-ru-uk.tzf.gz" -o "$pack"
echo "$sum  $pack" | sha256sum -c - > /dev/null
gunzip -c "$pack" > "$to/en.tzf"
cp app/assets/speech/silero_vad.onnx "$to/"
