#!/bin/sh
# Build little-piano with the vendored VIBE FM SDK, then add licences and cheat sheet.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT/sdk"
sh tools/build.sh ../firmware/little-piano
python3 ../scripts/package.py
