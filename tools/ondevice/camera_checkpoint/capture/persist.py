#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Save the exact active v1.6 camera checkpoint's selected volatile arms across reboot.

Do not replace the camera plugin, configuration, firmware or encoder. Disable
persistence before changing the camera build/config or debugging a hard lock.
"""
import argparse
import hashlib
import pathlib
import plistlib
import subprocess
import sys

import recovery as r
import receive as rx
import readback as rb

P = r.ROOT + "/persistent-camera-v1"
LABEL = "com.skeuse.camera-checkpoint"
PLIST = "/Library/LaunchDaemons/" + LABEL + ".plist"
TMP = "/private/var/tmp"
REQUIRED = (
    "skeuse_camera_fast_switch_v4",
    "skeuse_ae_compare_v1",
    "skeuse_ae_native_v1",
    "skeuse_metadata_ring_v1",
    "skeuse_metadata_warm_v1",
)
OPTIONAL = ("skeuse_camera_unpaced_switch_v1",)
HDR = "skeuse_metadata_hdr_v1"
PERSISTENT = r.BASE_FLAGS + (r.WIDE_FLAG, r.HDR_FLAG, "skeuse_metadata_hdr_required",
    r.TRACE_FLAG, "skeuse_camera_native12", "skeuse_camera_photo_rate20",
    "skeuse_video_legacy_pace", "skeuse_video_pacing_v3_phase",
    "skeuse_video_sensor_catalog", "skeuse_video_wide_fov")
CONFLICTS = (
    "skeuse_camera_unpaced_isolation_v1", "skeuse_video_native_unpaced",
    "skeuse_camera_warm_switch_v2", "skeuse_camera_drain_switch_v4",
    "skeuse_hdr_camera_armed", "skeuse_hdr_camera_request",
    "skeuse_hdr_bracket_target", "skeuse_ae_readback_bias_v1",
    "skeuse_ae_readback_params_v1", "skeuse_metadata_pool_v1",
    *("skeuse_metadata_" + s + "_v1" for s in
      ("alloc", "receive", "still", "probe", "dense", "tight", "sustain", "duplex", "rolling", "gain")),
)

# Fixed absolute paths in production. Tests relocate these into a temporary sandbox.
SETUP = rx.GUARD + f'''
p='{P}'
job='{PLIST}'
tmp='{TMP}'
'''
CHECK = rx.INSTALLED + f'''
for f in {' '.join(CONFLICTS)}; do
    test ! -e "$tmp/$f" || {{ echo "Conflicting arm: $f" >&2; exit 4; }}
done
for f in {' '.join(r.BASE_FLAGS + (r.WIDE_FLAG,))}; do
    test -f "$flags/$f" || {{ echo "Required persistent flag missing: $f" >&2; exit 4; }}
done
test ! -e "$flags/{r.TRACE_FLAG}" || {{ echo "HDR tracing active" >&2; exit 4; }}
test -s "$ave_dir/trial.videoencoder" && cmp -s "$ave" "$ave_dir/trial.videoencoder" &&
    test -s "$ave_plist" || {{ echo "Expected exact installed AVE encoder" >&2; exit 4; }}
'''
def mode_guard(hdr):
    variant = "hdr-on" if hdr else "hdr-off"
    guard = f'cmp -s "$cfg" "$root/{variant}.plist" || {{ echo "Expected {variant}; refusing" >&2; exit 4; }}\n'
    for flag in (r.HDR_FLAG, "skeuse_metadata_hdr_required"):
        guard += f'test {"-f" if hdr else "! -e"} "$flags/{flag}" || {{ echo "HDR flag mismatch: {flag}" >&2; exit 4; }}\n'
    return guard

# A one-shot launchd job; never restarts Camera/mediaserverd on boot, touches
# no system binaries, and restores nothing unless every checkpoint guard passes.
def boot_script():
    s = "#!/bin/sh\n# SPDX-License-Identifier: GPL-2.0-or-later\n" + SETUP
    s += '''umask 022
test -f "$p/enabled" || exit 0
echo "Camera checkpoint boot verification"
''' + CHECK
    s += '''
cmp -s "$version" "$p/version" && cmp -s "$target" "$p/plugin" &&
cmp -s "$cfg" "$p/config" && cmp -s "$firmware" "$p/firmware" &&
cmp -s "$ave" "$p/encoder" && cmp -s "$ave_plist" "$p/encoder.plist" ||
    { echo "Checkpoint bytes changed; no arms restored" >&2; exit 4; }
case "$(cat "$p/mode")" in
    normal)
''' + mode_guard(False) + '''
        ;;
    hdr)
''' + mode_guard(True) + '''
        ;;
    *) echo "Invalid checkpoint mode" >&2; exit 4;;
esac
'''
    s += f'''
for f in {' '.join(PERSISTENT)}; do
    if [ -e "$p/persistent/$f" ]; then
        test -f "$flags/$f" || {{ echo "Persistent setting changed: $f" >&2; exit 4; }}
    else
        test ! -e "$flags/$f" || {{ echo "Persistent setting changed: $f" >&2; exit 4; }}
    fi
done
for f in {' '.join(REQUIRED)}; do
    test -f "$p/arms/$f" || {{ echo "Incomplete saved arms: $f" >&2; exit 4; }}
done
if [ "$(cat "$p/mode")" = hdr ]; then
    test -f "$p/arms/{HDR}"
else
    test ! -e "$p/arms/{HDR}"
fi
# Validate every destination before creating any flags. Do not source a manifest
# and do not follow symlinks or replace an existing user's file.
for f in {' '.join(REQUIRED + OPTIONAL + (HDR,))}; do
    if [ -L "$tmp/$f" ] || {{ [ -e "$tmp/$f" ] && [ ! -f "$tmp/$f" ]; }}; then
        echo "Unexpected arm path: $f" >&2; exit 4
    fi
    if [ ! -e "$p/arms/$f" ] && [ -e "$tmp/$f" ]; then
        echo "Runtime configuration changed: $f" >&2; exit 4
    fi
done
created=""
rollback() {{
    code=$?
    trap - EXIT
    if [ "$code" != 0 ]; then
        for f in $created; do rm -f "$tmp/$f"; done
    fi
    exit "$code"
}}
trap rollback EXIT
for f in {' '.join(REQUIRED + OPTIONAL + (HDR,))}; do
    if [ -f "$p/arms/$f" ] && [ ! -e "$tmp/$f" ]; then
        # Record before creating so failures also remove partly created arms.
        created="$created $f"
        (set -C; : > "$tmp/$f")
        chmod 644 "$tmp/$f"
    fi
done
echo "Camera checkpoint restored ($(cat "$p/mode")); no media restart"
'''
    return s.encode()

def job_data():
    return plistlib.dumps({
        "Label": LABEL,
        "ProgramArguments": ["/bin/sh", P + "/restore-arms.sh"],
        "RunAtLoad": True,
        "StandardOutPath": P + "/boot.log",
        "StandardErrorPath": P + "/boot.log",
    })

def enable_script(hdr):
    script, job = boot_script(), job_data()
    s = CHECK + mode_guard(hdr) + '''
test ! -e "$p" && test ! -e "$job" || { echo "Checkpoint already exists; disable first" >&2; exit 4; }
'''
    s += f'''
for f in {' '.join(REQUIRED + ((HDR,) if hdr else ()))}; do
    test -f "$tmp/$f" && test ! -L "$tmp/$f" ||
        {{ echo "Current verified arm is missing: $f; do not guess its state" >&2; exit 4; }}
done
'''
    if not hdr:
        s += f'test ! -e "$tmp/{HDR}"\n'
    s += '''
umask 077
mkdir "$p"
installed=0
cleanup() {
    code=$?
    trap - EXIT
    if [ "$code" != 0 ]; then
        rm -f "$p/enabled"
        if [ "$installed" = 1 ]; then
            launchctl unload "$job" 2>/dev/null || true
            rm -f "$job"
        fi
        echo "Persistence not enabled; no camera binaries changed. Run disable to archive the partial setup." >&2
    fi
    exit "$code"
}
trap cleanup EXIT
mkdir "$p/arms" "$p/persistent"
'''
    for name, data in (("restore-arms.sh", script), ("job.plist", job)):
        s += f'dd bs=1 count={len(data)} of="$p/{name}" 2>/dev/null\n'
        s += f'test "$(wc -c < "$p/{name}" | tr -d " ")" = "{len(data)}"\n'
    s += '''
cp "$target" "$p/plugin"
cp "$cfg" "$p/config"
cp "$version" "$p/version"
cp "$firmware" "$p/firmware"
cp "$ave" "$p/encoder"
cp "$ave_plist" "$p/encoder.plist"
'''
    s += f'''
for f in {' '.join(REQUIRED + OPTIONAL + (HDR,))}; do
    if [ -f "$tmp/$f" ]; then
        test ! -L "$tmp/$f"
        touch "$p/arms/$f"
    fi
done
for f in {' '.join(PERSISTENT)}; do
    if [ -e "$flags/$f" ]; then touch "$p/persistent/$f"; fi
done
printf '%s\n' {'hdr' if hdr else 'normal'} > "$p/mode"
chmod 700 "$p/restore-arms.sh"
chown root:wheel "$p" "$p/restore-arms.sh" "$p/job.plist"
touch "$p/enabled"
# Run synchronously for diagnostics before loading the one-shot job.
# All current arms are present already, so this execution is a no-op.
 /bin/sh "$p/restore-arms.sh"
cp "$p/job.plist" "$job"
installed=1
chmod 644 "$job"
chown root:wheel "$job"
launchctl load "$job"
echo "Camera checkpoint saved. Reboot and check persist.py status."
'''
    return s, script + job

DISABLE = '''
# Never remove a job owned by a different installation.
if [ -e "$job" ]; then
    test -f "$p/job.plist" && cmp -s "$job" "$p/job.plist" ||
        { echo "Unexpected launchd plist; refusing" >&2; exit 4; }
fi
if [ -d "$p" ]; then
    rm -f "$p/enabled"
    if [ -e "$job" ]; then
        launchctl unload "$job" 2>/dev/null || true
        rm -f "$job"
    fi
    archive="$p.disabled.$(date +%s)"
    test ! -e "$archive"
    mv "$p" "$archive"
    echo "Boot persistence disabled; archive: $archive"
    echo "Current camera arms unchanged; normal trial controls still apply."
else
    echo "No camera checkpoint installed"
fi
'''
STATUS = '''
echo "=== Saved camera checkpoint ==="
if [ -f "$p/enabled" ]; then
    echo "Enabled: $(cat "$p/mode")"; ls -1 "$p/arms"
    [ -f "$p/boot.log" ] && tail -n 30 "$p/boot.log" || true
else echo "Disabled"; fi
'''
STATUS += f'''
echo "=== Current volatile arms ==="
for f in {' '.join(REQUIRED + OPTIONAL + (HDR,))}; do
    if [ -f "$tmp/$f" ]; then echo "$f on"; else echo "$f off"; fi
done
'''

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("command", choices=("enable", "status", "disable"))
    ap.add_argument("--experimental-hdr", action="store_true",
        help="Persist measured HDR (legacy compatibility option)")
    ap.add_argument("--native-hdr", action="store_true",
        help="Persist measured HDR only with the consolidated native HDR upgrade installed")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=2222)
    args = ap.parse_args()
    if (args.experimental_hdr or args.native_hdr) and args.command != "enable":
        ap.error("HDR options are only valid for enable")
    if args.experimental_hdr and args.native_hdr:
        ap.error("choose one HDR option")
    hdr=args.experimental_hdr or args.native_hdr
    ssh = ["ssh", "-o", "HostKeyAlgorithms=+ssh-rsa", "-o", "PubkeyAcceptedAlgorithms=+ssh-rsa",
           "-p", str(args.port), "root@" + args.host]
    def run(body, payload=None, capture=False):
        return subprocess.run(ssh + [SETUP + body], input=payload, check=True,
            stdout=subprocess.PIPE if capture else None).stdout
    if args.command == "enable":
        # Snapshot contains only the known firmware; no files copied to host.
        native_check = """grep -a -F -q '[native-hdr-gains-v1]' "$target" || { echo 'Install native HDR first' >&2; exit 4; }
""" if args.native_hdr else ""
        fw = run(CHECK + mode_guard(hdr) + native_check + 'cat "$firmware"\n', capture=True)
        if len(fw) != rb.SIZE or hashlib.sha256(fw).hexdigest() != rb.SHA:
            raise ValueError("Unexpected Poseidon firmware; refusing")
        s, payload = enable_script(hdr)
        run(s, payload)
    else:
        run(STATUS if args.command == "status" else DISABLE)

if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as e:
        sys.exit(e.returncode)
    except (OSError, ValueError) as e:
        print("ERROR:", e, file=sys.stderr)
        sys.exit(1)
