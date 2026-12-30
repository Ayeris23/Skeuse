#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the SE iOS 6 H.264 hardware bridge from source. No Apple binaries included.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO/tools/ondevice/h264hw"
OUT="$REPO/tools/ondevice/out/h264hw"
mkdir -p "$OUT"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
for name in daemon64 preflight32 plugin32; do
  if [ "$name" = daemon64 ]; then arch=arm64; ver=10.0; extra=(-Wno-incompatible-sysroot); else arch=armv7s; ver=6.0; extra=(-marm -Wno-incompatible-sysroot); fi
  xcrun --sdk iphoneos clang -target "$arch-apple-ios$ver" -isysroot "$SDK" -O2 -fno-stack-protector -D_FORTIFY_SOURCE=0 -Wall -Wextra "${extra[@]}" -c "$name.c" -o "$T/$name.o"
  xcrun nm -u "$T/$name.o" | awk '{print $NF}' | sort -u > "$T/undef.txt"
  python3 - "$T" "$arch" <<'PY'
import pathlib,sys
p=pathlib.Path(sys.argv[1]);arch=sys.argv[2]
syms=sorted(set(p.joinpath('undef.txt').read_text().split())|{'dyld_stub_binder'})
p.joinpath('libSystem.tbd').write_text('--- !tapi-tbd\ntbd-version: 4\ntargets: [ '+arch+'-ios ]\ninstall-name: /usr/lib/libSystem.B.dylib\nexports:\n  - targets: [ '+arch+'-ios ]\n    symbols: [ '+', '.join(syms)+' ]\n...\n')
print(arch,"imports:",', '.join(syms))
PY
  if [ "$name" = plugin32 ]; then
    xcrun --sdk iphoneos ld -arch "$arch" -dylib -platform_version ios "$ver" "$ver" -bind_at_load -install_name /System/Library/VideoDecoders/H264H2.videodecoder -exported_symbol _H264H2Register -o "$T/H264H2.videodecoder" "$T/$name.o" "$T/libSystem.tbd"
    out=H264H2.videodecoder
  else
    xcrun --sdk iphoneos ld -arch "$arch" -platform_version ios "$ver" "$ver" -bind_at_load -e _main -o "$T/$name" "$T/$name.o" "$T/libSystem.tbd"
    if [ "$name" = daemon64 ]; then
      mv "$T/$name" "$T/skeuse_videod"
      out=skeuse_videod
    else out="$name"; fi
  fi
  if [ "$arch" = arm64 ]; then
    python3 - "$T/$out" <<'PY'
import pathlib,struct,sys
p=pathlib.Path(sys.argv[1]);b=bytearray(p.read_bytes());assert struct.unpack_from("<I",b)[0]==0xfeedfacf
off=32
for _ in range(struct.unpack_from("<I",b,16)[0]):
    cmd,n=struct.unpack_from("<II",b,off);assert n>=8 and off+n<=len(b)
    if cmd==0xe:
        loc=struct.unpack_from("<I",b,off+8)[0]
        old=bytes(b[off+loc:off+n]).split(b"\0",1)[0];new=b"/usr/lib/dyld64\0"
        assert old==b"/usr/lib/dyld" and loc+len(new)<=n
        b[off+loc:off+n]=new.ljust(n-loc,b"\0");break
    off+=n
else:raise RuntimeError("No LC_LOAD_DYLINKER")
p.write_bytes(b)
PY
  fi
  codesign -f -s - "$T/$out"
  file "$T/$out"
done
# Publish only after all three compilation/signing steps have completed.
for out in skeuse_videod preflight32 H264H2.videodecoder; do
    install -m 755 "$T/$out" "$OUT/$out.new"
    mv -f "$OUT/$out.new" "$OUT/$out"
done
echo "H.264 bridge outputs: $OUT"
