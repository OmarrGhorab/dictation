#!/usr/bin/env bash
# Builds the website into dist/. Needs Blood, Clang with wasm-ld, and `npm ci`.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p target
rm -rf target/scene
npx esbuild scene/index.js --bundle --splitting --format=esm --minify --target=es2022 \
  --chunk-names='[name]-[hash]' --outdir=target/scene --log-level=warning
blood build wasm.bw_call -o target/parts.wasm --emit cdylib --target wasm32-unknown-unknown --opt z --lto full
blood run page.main
