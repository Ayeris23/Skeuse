#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Guarded opt-in A9 AE getters on the exact installed AE comparison build."""
import argparse
from datetime import datetime
import hashlib
import pathlib
import subprocess
import sys
import recovery as r
import exposure as a

HERE=pathlib.Path(__file__).resolve().parent
MARKER=b"[ae-readback-v1]"
SHA="bab997307ff2776aa46a9e70ce57f80dcb90d7d1401cbb45189953135243a06f"
SIZE=2613256
GUARD=r.GUARD+r'''
trial="$root/ae-readback-v1"
prior="$root/ae-compare-v1"
compare=/private/var/tmp/skeuse_ae_compare_v1
native=/private/var/tmp/skeuse_ae_native_v1
v4_fast=/private/var/tmp/skeuse_camera_fast_switch_v4
video_unpaced=/private/var/tmp/skeuse_camera_unpaced_switch_v1
bias=/private/var/tmp/skeuse_ae_readback_bias_v1
params=/private/var/tmp/skeuse_ae_readback_params_v1
firmware=/System/Library/MediaCapture/H6ISP/adc-poseidon.bin
'''
EXPERIMENT=a.EXPERIMENT_GUARD+r'''
test -e "$compare" || { echo 'AE comparison not armed; refusing' >&2; exit 4; }
test -s "$firmware" && test "$(wc -c < "$firmware" | tr -d ' ')" = 2613256 || { echo 'Unexpected Poseidon firmware size; refusing' >&2; exit 4; }
'''
PRIOR=r'''
test -s "$prior/installed" && test -s "$prior/trial.plugin" && grep -a -F -q '[ae-compare-v1]' "$prior/trial.plugin" || { echo 'Previous AE comparison backup missing; refusing' >&2; exit 4; }
if grep -a -F -q '[ae-readback-v1]' "$prior/trial.plugin"; then echo 'Invalid previous backup; refusing' >&2; exit 4; fi
'''
INSTALL_GUARD=r.MANAGED+r.NO_REQUESTS+EXPERIMENT+PRIOR+r'''
cmp -s "$target" "$prior/trial.plugin" || { echo 'Expected exact AE comparison plugin; refusing' >&2; exit 4; }
test ! -e "$trial" && test ! -e "$bias" && test ! -e "$params" || { echo 'Existing readback trial or arm; refusing' >&2; exit 4; }
test ! -e "$target.aereadback.new" && test ! -e "$root/deployed.aereadback.new" || { echo 'Existing staged replacement; refusing' >&2; exit 4; }
'''
INSTALLED=r.MANAGED+r.NO_REQUESTS+PRIOR+r'''
test -s "$trial/installed" && test -s "$trial/previous.plugin" && test -s "$trial/trial.plugin" || { echo 'Readback backup incomplete; refusing' >&2; exit 4; }
cmp -s "$trial/previous.plugin" "$prior/trial.plugin" && cmp -s "$target" "$trial/trial.plugin" && grep -a -F -q '[ae-readback-v1]' "$target" || { echo 'Unexpected active/previous plugin; refusing' >&2; exit 4; }
'''
STATUS=r.STATUS+r'''
echo '=== AE readback v1 ==='
if grep -a -F -q '[ae-readback-v1]' "$target"; then echo 'Readback plugin installed'; fi
if [ -e "$bias" ]; then echo 'Bias getter armed'; fi
if [ -e "$params" ]; then echo 'Parameter getter armed'; fi
if [ -e "$native" ]; then echo 'Native AE requested'; else echo 'Baseline AE requested'; fi
if [ -e "$v4_fast" ]; then echo 'Fast switch armed'; fi
if [ -e "$video_unpaced" ]; then echo 'Unpaced video armed'; fi
ls -l "$trial" 2>/dev/null || true
'''
FETCH=STATUS+r'''
echo '=== Existing AE/readback diagnostic log ==='
if [ -f "$logs/skeuse_h6isp.log" ]; then
    grep -E '\[ae-readback-v1\]|\[ae-compare-v1\]' "$logs/skeuse_h6isp.log" | tail -n 400 || true
fi
'''
# Reuse the previously tested byte-exact transaction, but with this
# experiment's own guards, unique staging names and rollback directory.
def install_script(old,new):
    s,payload=a.install_script(old,new)
    s=s.replace(a.INSTALL_GUARD,INSTALL_GUARD,1)
    s=s.replace("aecompare","aereadback")
    # Only the post-transfer artifact marker check is a new-build check.
    s=s.replace("grep -a -F -q '[ae-compare-v1]' \"$trial/trial.plugin\"",
                "grep -a -F -q '[ae-readback-v1]' \"$trial/trial.plugin\"")
    s=s.replace("AE comparison installed with existing highlight bias; diagnostics off. Video, v4 arms and backups unchanged.",
                "AE readback installed DISARMED; existing AE/video/v4 settings unchanged.")
    return s,payload

BIAS=INSTALLED+EXPERIMENT+r.STOP+r'''
rm -f "$params" "$bias"
n=0
if [ -f "$logs/skeuse_h6isp.log" ]; then n="$(wc -l < "$logs/skeuse_h6isp.log" | tr -d ' ')"; fi
case "$n" in ''|*[!0-9]*) echo 'Invalid log position; refusing' >&2; exit 4;; esac
echo "$((n+1))" > "$trial/bias-first-line"
touch "$bias"
chmod 644 "$bias"
'''+r.RESTART+"echo 'One bias GET per eligible rear-photo session. Close Camera after the sample.'\n"

PARAMS=INSTALLED+EXPERIMENT+r'''
test -e "$bias" && test ! -e "$params" && test -s "$trial/bias-first-line" || { echo 'Run bias first; refusing' >&2; exit 4; }
first="$(cat "$trial/bias-first-line")"
case "$first" in ''|*[!0-9]*) echo 'Invalid log position; refusing' >&2; exit 4;; esac
test "$first" -ge 1 && test -s "$logs/skeuse_h6isp.log" || { echo 'Missing bias evidence; refusing' >&2; exit 4; }
tail -n +"$first" "$logs/skeuse_h6isp.log" | grep -F -q '[ae-readback-v1] bias-ok' || { echo 'No verified bias response after arming; send fetch log. Refusing.' >&2; exit 4; }
'''+r.STOP+r'''
rm -f "$bias"
touch "$params"
chmod 644 "$params"
'''+r.RESTART+"echo 'Six bounded raw AE parameter GETs per eligible photo session; no frame metadata changes.'\n"

OFF=INSTALLED+r.STOP+'rm -f "$bias" "$params"\n'+r.RESTART+"echo 'Readback off; AE mode preserved.'\n"
RESTORE=r.NO_REQUESTS+PRIOR+r'''
test -s "$root/installed" && test -s "$bak/version" && test -s "$trial/previous.plugin" && test -s "$trial/trial.plugin" || { echo 'Missing rollback; refusing' >&2; exit 4; }
cmp -s "$version" "$bak/version" || { echo 'OS version changed; refusing' >&2; exit 4; }
if ! cmp -s "$cfg" "$root/hdr-off.plist" && ! cmp -s "$cfg" "$root/hdr-on.plist"; then echo 'Capture config changed; refusing' >&2; exit 4; fi
cmp -s "$trial/previous.plugin" "$prior/trial.plugin" || { echo 'Previous plugin changed; refusing' >&2; exit 4; }
grep -a -F -q '[ae-readback-v1]' "$trial/trial.plugin"
for f in "$target" "$root/deployed.plugin"; do
    if ! cmp -s "$f" "$trial/previous.plugin" && ! cmp -s "$f" "$trial/trial.plugin"; then echo "Unexpected content $f; refusing" >&2; exit 4; fi
done
test ! -e "$target.aereadback.restore" && test ! -e "$root/deployed.aereadback.restore" || { echo 'Staged restore exists; refusing' >&2; exit 4; }
archive="$trial.restored.$(date +%s)"
test ! -e "$archive"
cp -p "$trial/previous.plugin" "$target.aereadback.restore"
cp "$trial/previous.plugin" "$root/deployed.aereadback.restore"
chmod 644 "$root/deployed.aereadback.restore"
'''+r.STOP+r'''
rm -f "$bias" "$params"
mv "$target.aereadback.restore" "$target"
mv "$root/deployed.aereadback.restore" "$root/deployed.plugin"
cmp -s "$target" "$trial/previous.plugin"
cmp -s "$target" "$root/deployed.plugin"
mv "$trial" "$archive"
'''+r.RESTART+"echo 'Exact prior AE compare binary restored; existing AE/HDR/video/v4 settings preserved.'\n"

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("command",choices=("install","bias","params","off","status","fetch","restore"))
    ap.add_argument("--host",default="127.0.0.1")
    ap.add_argument("--port",type=int,default=2222)
    args=ap.parse_args()
    ssh=["ssh","-o","HostKeyAlgorithms=+ssh-rsa","-o","PubkeyAcceptedAlgorithms=+ssh-rsa","-p",str(args.port),"root@"+args.host]
    def run(s,data=None,capture=False):
        return subprocess.run(ssh+[GUARD+s],input=data,check=True,stdout=subprocess.PIPE if capture else None).stdout
    if args.command=="install":
        p=HERE/"out/H6ISP.mediacapture"
        if not p.is_file():raise ValueError("Run ./build.sh on Mac first")
        new=p.read_bytes()
        common=r.MARKERS+(r.NEW_MARKER,b"[mode-switch-v1]",b"[mode-switch-warm-v2]",b"[mode-switch-drain-v4]",b"[unpaced-switch-v1]",b"[ae-compare-v1]")
        if new[:4]!=b"\xce\xfa\xed\xfe" or not all(m in new for m in common+(MARKER,)):
            raise ValueError("Wrong readback build")
        snapshot=run(INSTALL_GUARD+'cat "$firmware" "$target"\n',capture=True)
        fw,old=snapshot[:SIZE],snapshot[SIZE:]
        if len(fw)!=SIZE or hashlib.sha256(fw).hexdigest()!=SHA:
            raise ValueError("Firmware SHA-256 mismatch, no changes")
        if old[:4]!=b"\xce\xfa\xed\xfe" or MARKER in old or not all(m in old for m in common):
            raise ValueError("Active plugin is not exact previous trial")
        d=HERE/"checkpoints"/datetime.now().strftime("%Y%m%d-%H%M%S-%f")
        d.mkdir(parents=True,mode=0o700)
        f=d/"H6ISP.mediacapture"
        with f.open("xb") as out:out.write(old)
        f.chmod(0o600)
        print("Verified Poseidon SHA-256",SHA)
        print("Prior plugin checkpoint:",d,hashlib.sha256(old).hexdigest())
        script,payload=install_script(old,new)
        run(script,payload)
    elif args.command=="fetch":
        data=run(FETCH,capture=True)
        path=HERE/("ae-readback-v1-"+datetime.now().strftime("%Y%m%d-%H%M%S-%f")+".log")
        with path.open("xb") as f:f.write(data)
        print("Saved",path)
    else:run({"bias":BIAS,"params":PARAMS,"off":OFF,"status":STATUS,"restore":RESTORE}[args.command])

if __name__=="__main__":
    try:main()
    except subprocess.CalledProcessError as e:sys.exit(e.returncode)
    except (OSError,ValueError) as e:print("ERROR:",e,file=sys.stderr);sys.exit(1)
