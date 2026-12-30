#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
xcrun --sdk iphoneos clang -target armv7s-apple-ios6.0 -isysroot "$SDK" -O2 -marm \
    -fno-stack-protector -ffreestanding -D_FORTIFY_SOURCE=0 -Wall -Wextra -Werror \
    -c trace.c -o out/trace.o
xcrun nm -u out/trace.o > out/undefined.txt
python3 - <<'PY'
from pathlib import Path
symbols=sorted(set(Path("out/undefined.txt").read_text().split())|{"dyld_stub_binder"})
assert all(s.startswith("_") or s=="dyld_stub_binder" for s in symbols),symbols
assert not any(s.startswith("___aeabi") or s in ("___udivdi3","___divdi3","___umoddi3","___moddi3") for s in symbols),symbols
Path("out/libSystem.tbd").write_text("--- !tapi-tbd\ntbd-version: 4\ntargets: [ armv7s-ios ]\ninstall-name: /usr/lib/libSystem.B.dylib\nexports:\n  - targets: [ armv7s-ios ]\n    symbols: [ "+", ".join(symbols)+" ]\n...\n")
PY
xcrun --sdk iphoneos ld -not_for_dyld_shared_cache -arch armv7s -dylib -platform_version ios 6.0 6.0 \
    -install_name /Library/SkeuSEHDRNative-v1/libSkeuSEHDRCompat.dylib \
    -bind_at_load -o out/libSkeuSEHDRCompat.dylib out/trace.o out/libSystem.tbd
codesign -f -s - out/libSkeuSEHDRCompat.dylib
file out/libSkeuSEHDRCompat.dylib
