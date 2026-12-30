#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Stage the ARM64 + ARMv7s pair into an *offline* SE iOS 6 rootfs.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$REPO/tools/ondevice/out/h264hw"
if [ "$#" -ne 1 ]; then echo "Usage: $0 <offline-ios6-staging-rootfs>" >&2; exit 1; fi
ROOTFS="$(cd "$1" && pwd -P)"
[ "$ROOTFS" != / ] || { echo "Refusing live root filesystem" >&2; exit 1; }
[ -f "$ROOTFS/System/Library/CoreServices/SystemVersion.plist" ] || { echo "Missing staged iOS SystemVersion.plist" >&2; exit 1; }
python3 - "$ROOTFS/System/Library/CoreServices/SystemVersion.plist" <<'PY'
import plistlib,sys
with open(sys.argv[1], "rb") as f:
    p=plistlib.load(f)
if p.get("ProductVersion")!="6.1.4" or p.get("ProductBuildVersion")!="10B350":
    raise SystemExit("H264 hardware bridge is staged only for SkeuSE iOS 6.1.4 (10B350)")
PY
[ -x "$ROOTFS/usr/lib/dyld64" ] && [ -s "$ROOTFS/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64" ] || {
    echo "Missing native iOS 10 ARM64 runtime; stage it before the video decoder" >&2; exit 1;
}
for f in skeuse_videod H264H2.videodecoder; do
    [ -s "$OUT/$f" ] || { echo "Run tools/build_h264hw_decoder.sh first" >&2; exit 1; }
done
D="$ROOTFS/Library/SkeuSEVideo"
T="$ROOTFS/System/Library/VideoDecoders/H264H2.videodecoder"
[ -f "$T" ] && [ ! -L "$T" ] || { echo "Missing regular legacy H264 decoder to back up" >&2; exit 1; }
mkdir -p "$D/run" "$ROOTFS/usr/libexec" "$ROOTFS/System/Library/LaunchDaemons"
chmod 755 "$D"
chmod 700 "$D/run"
if [ -e "$D/original.videodecoder" ]; then
    [ -s "$D/original.videodecoder" ] || exit 1
    if ! cmp -s "$T" "$D/original.videodecoder" &&
       ! cmp -s "$T" "$D/H264H2.videodecoder" &&
       ! cmp -s "$T" "$OUT/H264H2.videodecoder"; then
        echo "Unexpected decoder revision in staging; refusing to overwrite original backup" >&2; exit 1
    fi
else
    cp -p "$T" "$D/original.videodecoder"
fi
install -m 755 "$OUT/skeuse_videod" "$ROOTFS/usr/libexec/skeuse_videod"
install -m 755 "$OUT/H264H2.videodecoder" "$D/H264H2.videodecoder"
install -m 644 "$REPO/deploy/h264hw/com.skeuse.videod.plist" "$ROOTFS/System/Library/LaunchDaemons/com.skeuse.videod.plist"
# Atomic replacement of the existing decoder only after both service files are staged.
install -m 755 "$D/H264H2.videodecoder" "$T.skeuse-new"
mv -f "$T.skeuse-new" "$T"
if [ "$(id -u)" = 0 ]; then
    chown 0:0 "$D" "$D/original.videodecoder" "$D/H264H2.videodecoder" "$T" "$ROOTFS/usr/libexec/skeuse_videod" "$ROOTFS/System/Library/LaunchDaemons/com.skeuse.videod.plist"
    chown 501:501 "$D/run"
fi
echo "Staged SE iOS 6 H.264 bridge; prior decoder preserved in /Library/SkeuSEVideo/original.videodecoder"
