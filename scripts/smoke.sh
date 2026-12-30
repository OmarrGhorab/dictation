#!/usr/bin/env bash
# Usage: scripts/smoke.sh PROGRAM [ARGS...]
# Passes if the program opens and is still running after ten seconds. It exits at once with 2 if
# it can't open a window.
set -uo pipefail

"$@" &
pid=$!
for _ in $(seq 10); do
  sleep 1
  if ! kill -0 "$pid" 2>/dev/null; then
    wait "$pid"
    echo "The app closed by itself with exit code $?" >&2
    exit 1
  fi
done
kill "$pid" 2>/dev/null
echo "The app opened and stayed open"
