#!/usr/bin/env bash
# Prints the app's version, which lives only in app/package.blood.
set -euo pipefail

version=$(sed -nE 's/^ *version: "([0-9]+\.[0-9]+\.[0-9]+)"$/\1/p' "$(dirname "$0")/../app/package.blood")
[ -n "$version" ] || { echo "No version in app/package.blood" >&2; exit 1; }
echo "$version"
