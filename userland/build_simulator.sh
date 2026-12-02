#!/bin/bash
# MZ simulator for the browser: the same code as on the calculator (the Epsilon
# userland with the MZ shell), compiled to WebAssembly in one HTML page that opens with a
# double-click, without a calculator. Not published: simulateur/ is ignored by git.
#
#   bash userland/build_simulator.sh
#
# Output: simulateur/MZ-Simulateur.html
# Needs: the Emscripten SDK of epsilon-src/.emsdk-version (EMSDK=path, or installed into
# ~/.cache/mz-emsdk on the first run: git and network access).
# Installed apps (ARM code: games, MZ Play) do not run in a simulator.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$HERE")"
SRC="$HERE/epsilon-src/epsilon"
VERSION="$(cat "$HERE/epsilon-src/.emsdk-version")"
EMSDK="${EMSDK:-$HOME/.cache/mz-emsdk}"
if [ ! -x "$EMSDK/emsdk" ]; then
  git clone --depth 1 https://github.com/emscripten-core/emsdk.git "$EMSDK"
fi
if [ ! -x "$EMSDK/upstream/emscripten/emcc" ] || ! grep -q "$VERSION" "$EMSDK/.emscripten" 2>/dev/null; then
  "$EMSDK/emsdk" install "$VERSION"
  "$EMSDK/emsdk" activate "$VERSION"
fi
# shellcheck disable=SC1091
source "$EMSDK/emsdk_env.sh" >/dev/null 2>&1
python3 "$HERE/prepare_sources.py"
JOBS="${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu)}"
(cd "$SRC" && make -j"$JOBS" PLATFORM=web epsilon.html)
mkdir -p "$ROOT/simulateur"
# in French, under MZ's name
python3 - "$SRC/output/release/web/epsilon.html" "$ROOT/simulateur/MZ-Simulateur.html" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8").read()
s = re.sub(r"<html(?![^>]*\blang=)", '<html lang="fr"', s, count=1)
s = re.sub(r"<title>.*?</title>", "<title>Simulateur MZ-OS</title>", s, count=1, flags=re.S)
open(sys.argv[2], "w", encoding="utf-8").write(s)
PY
ls -l "$ROOT/simulateur/MZ-Simulateur.html"
