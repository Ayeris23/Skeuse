#!/bin/bash
# Stages the iOS 10.2.1 CommCenter as skeuse_commcenter10 (dyld64 + libSkeuSECC10Shim) into deploy/commcenter10.
set -euo pipefail
D="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$D/../.." && pwd)"
OUT="$ROOT/deploy/commcenter10"; SRC="$ROOT/work/mnt_ios10/System/Library/Frameworks/CoreTelephony.framework/Support/CommCenter"
SHIM_CFLAGS=""; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mkdir -p "$OUT/usr/lib" "$OUT/usr/libexec"
# build_shim <src.c> <install name> [flat-lookup symbols...]: arm64 dylib against a generated libSystem tbd
build_shim() {
    local src="$1" name="$2"; shift 2
    local o="$T/$(basename "$name" .dylib).o"
    xcrun clang -target arm64-apple-ios10.0 $SHIM_CFLAGS -O1 -fno-stack-protector -Wall -Wextra -Werror -Wno-unused-variable -Wno-incompatible-sysroot -c "$src" -o "$o"
    local syms
    syms=$( (nm -u "$o" | sed 's/^ *//' | grep -v -x -F -f <(printf '%s\n' "$@" _none_); echo dyld_stub_binder) | sort -u | paste -sd, - | sed 's/,/, /g')
    printf -- '--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-ios ]\ninstall-name: /usr/lib/libSystem.B.dylib\nexports:\n  - targets: [ arm64-ios ]\n    symbols: [ %s ]\n...\n' "$syms" > "$T/libSystem.tbd"
    xcrun ld -arch arm64 -platform_version ios 10.0 10.0 -dylib -not_for_dyld_shared_cache -no_warn_inits \
        -install_name "$name" -compatibility_version 1.0.0 -current_version 1.0.0 -bind_at_load \
        $(for f in "$@"; do printf -- '-U %s ' "$f"; done) -o "$OUT$name" "$o" "$T/libSystem.tbd"
    codesign -f -s - "$OUT$name"
}
# symbols from outside libSystem resolve by flat lookup (-U)
build_shim "$D/cc10_shim.c" /usr/lib/libSkeuSECC10Shim.dylib __ZN19CBSignUtilityLogger14setLogFunctionEPFvPKcE _SecKeyRawVerify
