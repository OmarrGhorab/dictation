#!/usr/bin/env bash
# Puts the language model that understands free requests into a folder, for Windows: llama.cpp's server (31 MB to download) and
# Qwen3.5 4B (2.7 GB, Apache 2.0). Both are pinned by their checksums.
# Usage: scripts/get-mind.sh <folder>
set -euo pipefail
to=$1
mkdir -p "$to"
to=$(cd "$to" && pwd)
build=b13815
server_sum=c030a95651ca5daf5d8a56636f00d94f67fc97779bd26741fb53b320a956a07b
model=https://huggingface.co/unsloth/Qwen3.5-4B-GGUF/resolve/e87f176479d0855a907a41277aca2f8ee7a09523/Qwen3.5-4B-Q4_K_M.gguf
model_sum=00fe7986ff5f6b463e62455821146049db6f9313603938a70800d1fb69ef11a4
if [ ! -f "$to/llama-server.exe" ]; then
    zip=$(mktemp)
    trap 'rm -f "$zip"' EXIT
    curl -fsSL --retry 3 "https://github.com/ggml-org/llama.cpp/releases/download/$build/llama-$build-bin-win-vulkan-x64.zip" -o "$zip"
    echo "$server_sum  $zip" | sha256sum -c - > /dev/null
    unzip -q -o -j "$zip" '*.dll' '*llama-server.exe' '*LICENSE*' -d "$to"
fi
if [ ! -f "$to/model.gguf" ]; then
    curl -fsSL --retry 3 "$model" -o "$to/model.part"
    echo "$model_sum  $to/model.part" | sha256sum -c - > /dev/null
    mv "$to/model.part" "$to/model.gguf"
fi
