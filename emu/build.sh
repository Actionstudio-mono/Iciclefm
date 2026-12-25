#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build the emulator: one HTML file with everything inside.   FM1BASE=path/to/fm1-base emu/build.sh [OUT.html]
set -e
cd "$(dirname "$0")"
FM1BASE="${FM1BASE:-../base}"
OUT="${1:-../ICICLE_FM1_emulator.html}"
C="clang --target=wasm32 -O2 -ffp-contract=off -std=gnu99 -ffreestanding -fno-builtin -fvisibility=hidden -DPLAT_HOST -I../app -I$FM1BASE/include"
T="$(mktemp -d)"
$C -c ../app/dsp.c -o "$T/dsp.o"
$C -c plat_web.c -o "$T/plat.o"
wasm-ld --no-entry --export-dynamic --gc-sections -z stack-size=65536 "$T/dsp.o" "$T/plat.o" -o "$T/icicle.wasm"
python3 - "$T/icicle.wasm" "$OUT" <<'PY'
import base64, sys
w = open(sys.argv[1], "rb").read()
h = open("index.src.html", encoding="utf-8").read()
j = open("engine.js", encoding="utf-8").read()
h = h.replace("/*ENGINE*/", j).replace("@@WASM@@", base64.b64encode(w).decode())
open(sys.argv[2], "w", encoding="utf-8").write(h)
print(sys.argv[2], len(h) // 1024, "KB; wasm", len(w) // 1024, "KB")
PY
rm -rf "$T"
