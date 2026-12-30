#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Persistent exact-frame HDR gain metadata and packed GPU output compatibility.

AI-assisted source; upgrades an existing exact v1.6 checkpoint on N69 only.
No changes to compatibility core, ISP firmware, HDR algorithm or calibration.
"""
import argparse
from datetime import datetime
import hashlib
import pathlib
import plistlib
import re
import struct
import subprocess
import sys
import recovery as r
import receive as rx
import readback as rb

HERE = pathlib.Path(__file__).resolve().parent
ROOT = "/Library/SkeuSEHDRNative-v1"
JOB = "/System/Library/LaunchDaemons/com.apple.mediaserverd.plist"
LIB = ROOT + "/libSkeuSEHDRCompat.dylib"
COMPAT = "/usr/lib/libSkeuSECompat.dylib"
MARKER = b"[native-hdr-gains-v1]"
GPU_MARKER = b"[hdrgpu-native-v1]"
LABEL = "com.apple.mediaserverd"
SETUP = rx.GUARD + f'''
n='{ROOT}'
media='{JOB}'
lib='{LIB}'
job_present() {{
    /bin/launchctl list | grep -E '[[:space:]]com[.]apple[.]mediaserverd$' >/dev/null
}}
'''
QUIET = r'''
test ! -e "$root/persistent-camera-v1" && test ! -e /Library/LaunchDaemons/com.skeuse.camera-checkpoint.plist ||
    { echo 'Disable boot persistence first with persist.py disable' >&2; exit 4; }
for d in /Library/SkeuSEHDRGPUTrace-v1 /Library/SkeuSEHDRGPUTrace-v1.1 /Library/SkeuSEHDRGPUFix-v1 /Library/SkeuSEHDRGPUValues-v1 /Library/SkeuSEHDRGPUMetadata-v1 /Library/SkeuSEHDRGPUGain-v1 /Library/SkeuSEHDRGPUGain-v2; do
    test ! -e "$d" && test ! -L "$d" ||
        { echo "Restore temporary HDR diagnostic first: $d" >&2; exit 4; }
done
'''
BASE = r.MANAGED + r.NO_REQUESTS + rx.PRIOR + QUIET
START = BASE + r'''
test -s "$trial/installed" && test -s "$trial/trial.plugin" &&
    cmp -s "$target" "$trial/trial.plugin" &&
    cmp -s "$trial/previous.plugin" "$prior/trial.plugin" ||
    { echo 'Exact active v1.6 checkpoint required' >&2; exit 4; }
test ! -L "$target" && test ! -L "$media" && test ! -L "$root/deployed.plugin" || { echo 'Unexpected symlink in active files; refusing' >&2; exit 4; }
test ! -e "$n" && test ! -L "$n" || { echo 'Native HDR directory already exists; restore first' >&2; exit 4; }
for f in "$target.hdrnative.new" "$root/deployed.hdrnative.new" "$media.hdrnative.new"; do
    test ! -e "$f" && test ! -L "$f" || { echo "Staging file exists: $f" >&2; exit 4; }
done
job_present || { echo 'Media job not listed; refusing' >&2; exit 4; }
'''
def patched_plist(raw):
    p = plistlib.loads(raw)
    if p.get("Label") != LABEL or p.get("Disabled"):
        raise ValueError("Unexpected media job label/state")
    env = p.get("EnvironmentVariables")
    old = env.get("DYLD_INSERT_LIBRARIES") if isinstance(env, dict) else None
    if not isinstance(old, str) or COMPAT not in old.split(":") or any("SkeuSEHDR" in s for s in old.split(":")):
        raise ValueError("Unexpected media job injection chain; restore prior trials")
    owner = p.get("UserName","root")
    if not isinstance(owner,str) or not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_-]*",owner):
        raise ValueError("Unexpected media job owner")
    env["DYLD_INSERT_LIBRARIES"] = old + ":" + LIB
    return plistlib.dumps(p, fmt=plistlib.FMT_BINARY if raw.startswith(b"bplist") else plistlib.FMT_XML, sort_keys=False), owner

def dylib_ok(data, marker):
    if len(data)<28 or marker not in data:return False
    magic,cpu,sub,typ=struct.unpack_from("<IIII",data)
    return magic==0xfeedface and cpu==12 and sub&0xffffff==11 and typ==6

# Staged writes, exact backup verification, install under stopped media job.
# An interruption leaves both sets of known bytes in n; restore handles
# a partially completed commit and never overwrites unrelated files.
COMMIT = r'''
test -d "$n" && test ! -L "$n"
cmp -s "$target" "$n/previous.plugin" && cmp -s "$target" "$trial/trial.plugin" &&
cmp -s "$target" "$root/deployed.plugin" &&
cmp -s "$media" "$n/original.plist" &&
cmp -s "$lib" "$n/expected.dylib" &&
grep -a -F -q '[native-hdr-gains-v1]' "$n/trial.plugin" &&
grep -a -F -q '[hdrgpu-native-v1]' "$lib"
cp "$n/trial.plugin" "$target.hdrnative.new"
cp "$n/trial.plugin" "$root/deployed.hdrnative.new"
cp "$n/media.plist" "$media.hdrnative.new"
chown root:wheel "$target.hdrnative.new" "$root/deployed.hdrnative.new" "$media.hdrnative.new"
chmod 755 "$target.hdrnative.new"
chmod 644 "$root/deployed.hdrnative.new" "$media.hdrnative.new"
phase=0
rollback() {
    rc=$?
    trap - EXIT
    if [ "$rc" != 0 ]; then
        rm -f "$n/enabled" "$n/installed"
        if [ "$phase" -ge 2 ] && job_present; then /bin/launchctl unload "$media" || true; fi
        if [ "$phase" -ge 2 ]; then
            if cp "$n/previous.plugin" "$target.hdrnative.new" &&
               cp "$n/previous.plugin" "$root/deployed.hdrnative.new" &&
               cp "$n/original.plist" "$media.hdrnative.new" &&
               chown root:wheel "$target.hdrnative.new" "$root/deployed.hdrnative.new" "$media.hdrnative.new" &&
               chmod 755 "$target.hdrnative.new" &&
               chmod 644 "$root/deployed.hdrnative.new" "$media.hdrnative.new" &&
               mv "$target.hdrnative.new" "$target" &&
               mv "$root/deployed.hdrnative.new" "$root/deployed.plugin" &&
               mv "$media.hdrnative.new" "$media"; then
                if ! job_present; then /bin/launchctl load "$media" || true; fi
            else echo 'Rollback incomplete. Leave Camera closed; run restore.' >&2; fi
        elif [ "$phase" -ge 1 ] && ! job_present; then /bin/launchctl load "$media" || true
        fi
        echo 'Install interrupted; backups retained. Run status or restore.' >&2
    fi
    exit "$rc"
}
trap rollback EXIT
killall Camera 2>/dev/null || true
phase=1
/bin/launchctl unload "$media"
if job_present; then echo 'Media job did not unload; refusing' >&2; exit 4; fi
phase=2
mv "$target.hdrnative.new" "$target"
mv "$root/deployed.hdrnative.new" "$root/deployed.plugin"
mv "$media.hdrnative.new" "$media"
touch "$n/enabled"
chmod 644 "$n/enabled"
cmp -s "$target" "$n/trial.plugin"
cmp -s "$target" "$root/deployed.plugin"
cmp -s "$media" "$n/media.plist"
/bin/launchctl load "$media"
/bin/launchctl start com.apple.mediaserverd || true
sleep 2
job_present
echo complete > "$n/installed"
echo 'Native HDR upgrade installed. Verify Camera and collect log before enabling boot persistence.'
'''
RESTORE = QUIET + r.NO_REQUESTS + r'''
test -d "$n" && test ! -L "$n" || { echo 'No native HDR directory'; exit 0; }
test -s "$n/previous.plugin" && test -s "$n/trial.plugin" && test -s "$n/original.plist" && test -s "$n/media.plist" &&
    cmp -s "$n/previous.plugin" "$trial/trial.plugin" &&
    cmp -s "$version" "$bak/version" ||
    { echo 'Missing or changed rollback snapshot; refusing' >&2; exit 4; }
for f in "$target" "$root/deployed.plugin"; do
    cmp -s "$f" "$n/previous.plugin" || cmp -s "$f" "$n/trial.plugin" ||
        { echo "Unexpected plugin $f; refusing" >&2; exit 4; }
done
cmp -s "$media" "$n/original.plist" || cmp -s "$media" "$n/media.plist" ||
    { echo 'Unexpected media plist; refusing' >&2; exit 4; }
# Restore only known staging content; never overwrite a non-regular path.
for f in "$target.hdrnative.new" "$root/deployed.hdrnative.new" "$media.hdrnative.new"; do
    test ! -L "$f" && { test ! -e "$f" || test -f "$f"; }
done
rm -f "$n/enabled"
killall Camera 2>/dev/null || true
if job_present; then /bin/launchctl unload "$media"; fi
if job_present; then echo 'Media job still listed; refusing' >&2; exit 4; fi
cp "$n/previous.plugin" "$target.hdrnative.new"
cp "$n/previous.plugin" "$root/deployed.hdrnative.new"
cp "$n/original.plist" "$media.hdrnative.new"
chown root:wheel "$target.hdrnative.new" "$root/deployed.hdrnative.new" "$media.hdrnative.new"
chmod 755 "$target.hdrnative.new"
chmod 644 "$root/deployed.hdrnative.new" "$media.hdrnative.new"
mv "$target.hdrnative.new" "$target"
mv "$root/deployed.hdrnative.new" "$root/deployed.plugin"
mv "$media.hdrnative.new" "$media"
cmp -s "$target" "$trial/trial.plugin"
cmp -s "$target" "$root/deployed.plugin"
cmp -s "$media" "$n/original.plist"
/bin/launchctl load "$media"
/bin/launchctl start com.apple.mediaserverd || true
job_present
archive="$n-restored-$(date +%s)"
test ! -e "$archive"
mv "$n" "$archive"
echo "Previous camera plugin and media job restored; backup: $archive"
echo 'Previous HDR bug returns; turn HDR off with recovery.py hdr-off if needed.'
'''
STATUS = r'''
echo '=== Native HDR compatibility ==='
/bin/launchctl list | grep -E '[[:space:]]com[.]apple[.]mediaserverd$' || true
if [ -s "$n/installed" ] && [ -f "$n/enabled" ] &&
    cmp -s "$target" "$n/trial.plugin" && cmp -s "$target" "$root/deployed.plugin" &&
    cmp -s "$media" "$n/media.plist" && cmp -s "$lib" "$n/expected.dylib"; then
    echo 'Native HDR install verified'
else echo 'Native HDR not installed or incomplete'; fi
if [ -f "$n/trace.log" ]; then tail -n 30 "$n/trace.log"; fi
'''
COLLECT = STATUS + r'''
echo '=== GPU ==='
if [ -f "$n/trace.log" ]; then tail -n 400 "$n/trace.log"; fi
echo '=== Camera metadata ==='
if [ -f "$logs/skeuse_h6isp.log" ]; then
    grep -E '\[native-hdr-gains-v1\]|\[native-hdr-roles-v1\]|\[metadata-hdr-v1\]' "$logs/skeuse_h6isp.log" | tail -n 240 || true
fi
'''

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("command",choices=("install","status","collect","restore"))
    ap.add_argument("--host",default="127.0.0.1");ap.add_argument("--port",type=int,default=2222)
    args=ap.parse_args()
    ssh=["ssh","-o","HostKeyAlgorithms=+ssh-rsa","-o","PubkeyAcceptedAlgorithms=+ssh-rsa",
         "-o","ControlMaster=auto","-o","ControlPath=/tmp/skeuse_native_%C","-o","ControlPersist=5m",
         "-p",str(args.port),"root@"+args.host]
    def remote(cmd,data=None):
        return subprocess.check_output(ssh+[SETUP+cmd],input=data)
    version=plistlib.loads(remote('cat "$version"'))
    if (version.get("ProductVersion"),version.get("ProductBuildVersion"))!=("6.1.4","10B350"):
        raise ValueError("Only iOS 6.1.4 / 10B350 is supported")
    if args.command=="install":
        new=(HERE/"out/H6ISP.mediacapture").read_bytes()
        gpu=(HERE.parent/"hdr_gpu/native/out/libSkeuSEHDRCompat.dylib").read_bytes()
        if not dylib_ok(new,MARKER) or rx.MARKER not in new or not all(m in new for m in r.MARKERS) or not dylib_ok(gpu,GPU_MARKER):
            raise ValueError("Expected both native HDR armv7s builds. Run the two build.sh scripts.")
        old=remote(START+'cat "$target"')
        raw=remote(START+'cat "$media"')
        fw=remote(START+'cat "$firmware"')
        if not dylib_ok(old,rx.MARKER) or MARKER in old or len(fw)!=rb.SIZE or hashlib.sha256(fw).hexdigest()!=rb.SHA:
            raise ValueError("Wrong v1.6 plugin or Poseidon firmware SHA")
        patched,owner=patched_plist(raw)
        stamp=datetime.now().strftime("%Y%m%d-%H%M%S-%f")
        checkpoint=HERE/"checkpoints"/("native-hdr-"+stamp)
        checkpoint.mkdir(parents=True,mode=0o700)
        for name,contents in (("H6ISP.mediacapture",old),("mediaserverd.plist",raw)):
            f=checkpoint/name;f.write_bytes(contents);f.chmod(0o600)
        print("Local rollback checkpoint:",checkpoint,flush=True)
        remote(START+'umask 077; mkdir "$n"; chmod 755 "$n"')
        for name,data in (("previous.plugin",old),("trial.plugin",new),("original.plist",raw),
                          ("media.plist",patched),("expected.dylib",gpu),("libSkeuSEHDRCompat.dylib",gpu)):
            path=ROOT+"/"+name
            remote(f'umask 077; cat > {path}',data)
            if hashlib.sha256(remote(f'cat {path}')).digest()!=hashlib.sha256(data).digest():
                raise ValueError(f"Upload verification failed: {name}. No active files changed.")
        remote(f'umask 077; : > "$n/trace.log"; chown {owner} "$n/trace.log"; chmod 755 "$lib"')
        print(remote(COMMIT).decode(errors="replace"),end="")
        print(remote(STATUS).decode(errors="replace"),end="")
    elif args.command=="collect":
        data=remote(COLLECT)
        dest=HERE/"logs"/("hdr-native-v1-"+datetime.now().strftime("%Y%m%d-%H%M%S-%f")+".log")
        dest.parent.mkdir(exist_ok=True)
        with dest.open("xb") as fp:fp.write(data)
        print("Saved",dest); print(data.decode(errors="replace")[-3000:])
    else:
        print(remote(STATUS if args.command=="status" else RESTORE).decode(errors="replace"),end="")
if __name__=="__main__":
    try:main()
    except (OSError,ValueError,subprocess.CalledProcessError) as e:
        print("ERROR:",e,file=sys.stderr);sys.exit(1)
