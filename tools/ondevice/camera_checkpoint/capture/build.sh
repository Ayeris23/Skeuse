#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
echo "Using iPhoneOS SDK: $SDK"
xcrun --sdk iphoneos clang -target armv7s-apple-ios6.0 -isysroot "$SDK" \
  -O2 -marm -fno-stack-protector -ffreestanding -Wall -Wextra \
  -c src/h6isp_mediacapture.c -o out/h6isp_mediacapture.o
xcrun --sdk iphoneos clang -target armv7s-apple-ios6.0 -isysroot "$SDK" \
  -O2 -marm -fno-stack-protector -ffreestanding -Wall -Wextra \
  -c src/hdr_fusion.c -o out/hdr_fusion.o
xcrun --sdk iphoneos ld -arch armv7s -dylib -platform_version ios 6.0 6.0 \
  -install_name /System/Library/MediaCapture/H6ISP.mediacapture \
  -exported_symbol _H6ISPCaptureDeviceCreate \
  -o out/H6ISP.mediacapture out/h6isp_mediacapture.o out/hdr_fusion.o tbd/libSystem.tbd
codesign -f -s - out/H6ISP.mediacapture
file out/H6ISP.mediacapture
