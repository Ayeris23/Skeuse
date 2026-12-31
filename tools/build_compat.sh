#!/bin/bash
# Skeuse - iOS 6.1.4 on iPhone SE (1st gen, A9).
# Copyright (C) 2026  KiwiOnGit
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

# Builds deploy/se_hardware/usr/lib/libSkeuSECompat.dylib (armv7s): iOS 10 symbol shims, Metal/GL glue, and the per-process
# modules (skeuse_*.c, libSkeuSE*.c; each gates itself by getprogname() and has an off-switch file in /private/var/tmp).
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
extra=()
more=""
if [ "${SKEUSE_SE_MAPS_TRIAL:-0}" = 1 ]; then
  extra=(-DSKEUSE_SE_MAPS_TRIAL=1)
  more="ondevice/ios7/skeuse_mshook7 se_wk26_vm se_wk26_handoff"
  if [ -z "${1:-}" ]; then echo "Trial requires a separate output file" >&2; exit 2; fi
fi
for f in skeuse_enhancements skeuse_ios7api skeuse_sbfix skeuse_mtpower skeuse_appstore skeuse_ca_flush skeuse_weather skeuse_stocks skeuse_veteris skeuse_tweaks skeuse_camtrace skeuse_maps skeuse_facetime skeuse_model5 skeuse_music libSkeuSE2FA libSkeuSESafari skeuse_compat skeuse_mtlc_client skeuse_gl_rowbytes skeuse_eagl_queue skeuse_iosurface_align skeuse_prof skeuse_swaptrace skeuse_akslock $more; do
  lang=()
  if [ "$f" = skeuse_music ]; then lang=(-x objective-c); fi
  xcrun clang "${lang[@]}" -target armv7s-apple-ios6.0 -O1 -marm -fblocks -fno-stack-protector -Wall ${SKEUSE_SIGNIN_TRACE:+-DSKEUSE_SIGNIN_TRACE=1} "${extra[@]}" -c "$f.c" -o "$T/${f##*/}.o"
done
OUT=${1:-../deploy/se_hardware/usr/lib/libSkeuSECompat.dylib}
xcrun ld -not_for_dyld_shared_cache -arch armv7s -dylib -platform_version ios 6.0 6.0 -install_name /usr/lib/libSkeuSECompat.dylib \
  -compatibility_version 1.0 -current_version 1.0 -U _LBGetApplicationDocumentUsageInformation -U _objc_exception_throw \
  ${SKEUSE_SIGNIN_TRACE:+-U _SSLWrite -U _SSLRead} -o "$OUT" "$T"/*.o compat_tbd/*.tbd
codesign -f -s - "$OUT"
nm -gU "$OUT" | awk '{print $3}'
