#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
echo "Using iPhoneOS SDK: $SDK"
make_tbd() {
    local obj="$1" tbd="$2" arch="$3"
    xcrun nm -u "$obj" > "$tbd.undef"
    python3 - "$tbd" "$arch" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]); arch=sys.argv[2]
syms=sorted(set(Path(str(p)+".undef").read_text().split())|{"dyld_stub_binder"})
assert all(s.startswith("_") or s=="dyld_stub_binder" for s in syms),syms
assert not any(s.startswith("___aeabi") or s in ("___udivdi3","___divdi3","___umoddi3","___moddi3") for s in syms),syms
p.write_text(f"--- !tapi-tbd\ntbd-version: 4\ntargets: [ {arch}-ios ]\ninstall-name: /usr/lib/libSystem.B.dylib\nexports:\n  - targets: [ {arch}-ios ]\n    symbols: [ "+", ".join(syms)+" ]\n...\n")
PY
}
FLAGS=(-isysroot "$SDK" -O2 -fno-stack-protector -D_FORTIFY_SOURCE=0 -Wall -Wextra)
xcrun --sdk iphoneos clang -target arm64-apple-ios10.0 "${FLAGS[@]}" -c src/daemon.c -o out/daemon.o
make_tbd out/daemon.o out/libSystem64.tbd arm64
xcrun --sdk iphoneos ld -arch arm64 -platform_version ios 10.0 10.0 -bind_at_load -e _main \
    -o out/ave_bridge out/daemon.o out/libSystem64.tbd
python3 - <<'PY'
from pathlib import Path
import struct
p=Path("out/ave_bridge");b=bytearray(p.read_bytes());assert struct.unpack_from("<I",b)[0]==0xfeedfacf
off=32
for _ in range(struct.unpack_from("<I",b,16)[0]):
    cmd,size=struct.unpack_from("<II",b,off)
    assert 8<=size<=len(b)-off
    if cmd==0xe:
        no=struct.unpack_from("<I",b,off+8)[0];old=bytes(b[off+no:off+size]).split(b"\0",1)[0]
        new=b"/usr/lib/dyld64\0";assert old==b"/usr/lib/dyld" and no+len(new)<=size
        b[off+no:off+size]=new.ljust(size-no,b"\0");break
    off+=size
else:raise SystemExit("No LC_LOAD_DYLINKER")
p.write_bytes(b)
PY
codesign -f -s - out/ave_bridge
xcrun --sdk iphoneos clang -target armv7s-apple-ios6.0 "${FLAGS[@]}" -marm -ffreestanding -c src/preflight.c -o out/preflight.o
make_tbd out/preflight.o out/libSystemPre.tbd armv7s
xcrun --sdk iphoneos ld -arch armv7s -platform_version ios 6.0 6.0 -bind_at_load -e _main \
    -o out/preflight out/preflight.o out/libSystemPre.tbd
codesign -f -s - out/preflight
xcrun --sdk iphoneos clang -target armv7s-apple-ios6.0 "${FLAGS[@]}" -marm -ffreestanding -c src/plugin.c -o out/plugin.o
make_tbd out/plugin.o out/libSystemPlugin.tbd armv7s
xcrun --sdk iphoneos ld -arch armv7s -dylib -platform_version ios 6.0 6.0 -bind_at_load \
    -install_name /System/Library/VideoEncoders/H264H2.videoencoder \
    -exported_symbol _H264H2EncoderRegister \
    -o out/H264H2.videoencoder out/plugin.o out/libSystemPlugin.tbd
codesign -f -s - out/H264H2.videoencoder
file out/ave_bridge out/preflight out/H264H2.videoencoder
otool -l out/ave_bridge | grep -A3 LC_LOAD_DYLINKER
