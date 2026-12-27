#!/usr/bin/env python3
"""Reversible exposure comparison over the verified unpaced/v4 camera build."""
import argparse
from datetime import datetime
import hashlib
import pathlib
import subprocess
import sys
import recovery as r

HERE=pathlib.Path(__file__).resolve().parent
MARKER=b"[ae-compare-v1]"
GUARD=r.GUARD+r'''
trial="$root/ae-compare-v1"
prior="$root/unpaced-switch-v1"
compare=/private/var/tmp/skeuse_ae_compare_v1
native=/private/var/tmp/skeuse_ae_native_v1
v4_fast=/private/var/tmp/skeuse_camera_fast_switch_v4
video_unpaced=/private/var/tmp/skeuse_camera_unpaced_switch_v1
'''
EXPERIMENT_GUARD=r'''
cmp -s "$cfg" "$root/hdr-off.plist" && test ! -e "$flags/skeuse_nativehdr_bracket_enabled" || { echo 'Disable HDR capability first: python3 recovery.py hdr-off; refusing' >&2; exit 4; }
for f in skeuse_camera_nativecfg skeuse_camera_fullstream skeuse_camera_yuvphoto skeuse_camera_photo_rate_native; do
    test -e "$flags/$f" || { echo "Expected native 12MP photo flag $f; refusing" >&2; exit 4; }
done
test ! -e "$flags/skeuse_nativehdr_trace" || { echo 'Native HDR trace active; refusing' >&2; exit 4; }
for f in /private/var/tmp/skeuse_camera_unpaced_isolation_v1 /private/var/tmp/skeuse_video_native_unpaced /private/var/tmp/skeuse_camera_warm_switch_v2; do
    test ! -e "$f" || { echo "Conflicting earlier experiment $f; refusing" >&2; exit 4; }
done
'''
INSTALL_GUARD=r.MANAGED+r.NO_REQUESTS+EXPERIMENT_GUARD+r'''
test -s "$prior/installed" && test -s "$prior/trial.plugin" && cmp -s "$target" "$prior/trial.plugin" && grep -a -F -q '[unpaced-switch-v1]' "$target" || { echo 'Expected exact unpaced/v4 camera baseline; refusing' >&2; exit 4; }
test ! -e "$trial" && test ! -e "$compare" && test ! -e "$native" || { echo 'Existing AE comparison backup or arm; refusing' >&2; exit 4; }
if grep -a -F -q '[ae-compare-v1]' "$target"; then echo 'AE comparison already installed; refusing' >&2; exit 4; fi
test ! -e "$target.aecompare.new" && test ! -e "$root/deployed.aecompare.new" || { echo 'Existing staged replacement; refusing' >&2; exit 4; }
'''
INSTALLED=r.MANAGED+r.NO_REQUESTS+r'''
test -s "$trial/installed" && test -s "$trial/previous.plugin" && test -s "$trial/trial.plugin" || { echo 'AE comparison backup missing; refusing' >&2; exit 4; }
grep -a -F -q '[ae-compare-v1]' "$target" && cmp -s "$target" "$trial/trial.plugin" || { echo 'Unexpected AE comparison plugin; refusing' >&2; exit 4; }
grep -a -F -q '[unpaced-switch-v1]' "$trial/previous.plugin"
test -s "$prior/installed" && cmp -s "$prior/trial.plugin" "$trial/previous.plugin" || { echo 'Exact prior rollback backup changed; refusing' >&2; exit 4; }
if grep -a -F -q '[ae-compare-v1]' "$trial/previous.plugin"; then echo 'Invalid prior plugin backup; refusing' >&2; exit 4; fi
'''
AE_STATUS=r'''
echo '=== AE compare v1 ==='
if grep -a -F -q '[ae-compare-v1]' "$target"; then echo 'AE comparison plugin installed'; else echo 'AE comparison plugin NOT installed'; fi
if [ -e "$compare" ] && [ -e "$native" ]; then echo 'Native AE requested'; elif [ -e "$compare" ]; then echo 'Highlight baseline, diagnostics armed'; else echo 'Regular bias, diagnostics off'; fi
if [ -e "$v4_fast" ]; then echo 'v4 fast armed'; else echo 'v4 fast not armed'; fi
if [ -e "$video_unpaced" ]; then echo 'Unpaced video armed'; else echo 'Unpaced video not armed'; fi
ls -l "$trial" 2>/dev/null || true
'''
STATUS=r.STATUS+AE_STATUS
FETCH=r.LOGS+AE_STATUS+r'''
echo '=== AE comparison markers ==='
if [ -f "$logs/skeuse_h6isp.log" ]; then
    grep -E '\[ae-compare-v1\]|RearExposureBias|HighlightBias' "$logs/skeuse_h6isp.log" | tail -n 650 || true
fi
'''
def install_script(old,new):
    s=INSTALL_GUARD+r'''
mkdir -m 700 "$trial"
chown root:wheel "$trial"
'''
    for name,data in (("expected.plugin",old),("trial.plugin",new)):
        s+=f'dd bs=1 count={len(data)} of="$trial/{name}" 2>/dev/null\n'
        s+=f'test "$(wc -c < "$trial/{name}" | tr -d " ")" = "{len(data)}"\n'
    s+=r'''
cmp -s "$target" "$trial/expected.plugin" && cmp -s "$target" "$root/deployed.plugin" || { echo 'Device plugin changed since snapshot; refusing' >&2; exit 4; }
grep -a -F -q '[ae-compare-v1]' "$trial/trial.plugin"
cp -p "$target" "$trial/previous.plugin"
cmp -s "$target" "$trial/previous.plugin"
cp "$trial/trial.plugin" "$target.aecompare.new"
cp "$trial/trial.plugin" "$root/deployed.aecompare.new"
chown root:wheel "$target.aecompare.new" "$root/deployed.aecompare.new"
chmod 755 "$target.aecompare.new"
chmod 644 "$root/deployed.aecompare.new"
replaced=0
cleanup() {
    rc=$?
    trap - EXIT
    if [ "$rc" != 0 ] && [ "$replaced" = 1 ]; then
        echo 'Install interrupted; reverting both plugin copies' >&2
        if cp -p "$trial/previous.plugin" "$target.aecompare.rollback" &&
           cp "$trial/previous.plugin" "$root/deployed.aecompare.rollback" &&
           mv -f "$target.aecompare.rollback" "$target" &&
           chmod 644 "$root/deployed.aecompare.rollback" &&
           mv -f "$root/deployed.aecompare.rollback" "$root/deployed.plugin"; then
            rm -f "$trial/installed" "$target.aecompare.new" "$root/deployed.aecompare.new"
''' + r.RESTART + r'''
        else echo 'Rollback incomplete; leave Camera closed and retain backups' >&2; fi
    fi
    exit "$rc"
}
trap cleanup EXIT
''' + r.STOP + r'''
replaced=1
mv "$target.aecompare.new" "$target"
mv "$root/deployed.aecompare.new" "$root/deployed.plugin"
cmp -s "$target" "$trial/trial.plugin"
cmp -s "$target" "$root/deployed.plugin"
echo complete > "$trial/installed"
''' + r.RESTART + r'''
replaced=0
echo 'AE comparison installed with existing highlight bias; diagnostics off. Video, v4 arms and backups unchanged.'
'''
    return s,old+new
BASELINE=INSTALLED+EXPERIMENT_GUARD+r.STOP+r'''
rm -f "$native"
touch "$compare"
chmod 644 "$compare"
'''+r.RESTART+"echo 'Baseline highlight bias, exposure diagnostics on.'\n"
NATIVE=INSTALLED+EXPERIMENT_GUARD+r.STOP+r'''
touch "$compare" "$native"
chmod 644 "$compare" "$native"
'''+r.RESTART+"echo 'Native ISP AE requested for rear 12MP full-range photo only.'\n"
OFF=INSTALLED+r.STOP+'rm -f "$compare" "$native"\n'+r.RESTART+"echo 'Original highlight protection restored; AE diagnostics off.'\n"
# Do not require MANAGED cmp during a partial install: each current copy must
# instead equal one of the two verified backups. Preserve every recovery flag.
RESTORE=r.NO_REQUESTS+r'''
test -s "$root/installed" && test -s "$bak/version" && test -s "$trial/previous.plugin" && test -s "$trial/trial.plugin" || { echo 'Missing recovery/experiment backup; refusing' >&2; exit 4; }
cmp -s "$version" "$bak/version" || { echo 'OS version changed; refusing' >&2; exit 4; }
if ! cmp -s "$cfg" "$root/hdr-off.plist" && ! cmp -s "$cfg" "$root/hdr-on.plist"; then echo 'Capture config changed; refusing' >&2; exit 4; fi
grep -a -F -q '[camera-recovery-v1]' "$trial/previous.plugin"
grep -a -F -q '[unpaced-switch-v1]' "$trial/previous.plugin"
test -s "$prior/installed" && cmp -s "$prior/trial.plugin" "$trial/previous.plugin" || { echo 'Exact prior rollback backup changed; refusing' >&2; exit 4; }
if grep -a -F -q '[ae-compare-v1]' "$trial/previous.plugin"; then echo 'Invalid prior plugin; refusing' >&2; exit 4; fi
grep -a -F -q '[ae-compare-v1]' "$trial/trial.plugin"
for f in "$target" "$root/deployed.plugin"; do
    if ! cmp -s "$f" "$trial/previous.plugin" && ! cmp -s "$f" "$trial/trial.plugin"; then echo "Unexpected plugin content $f; refusing" >&2; exit 4; fi
done
test ! -e "$target.aecompare.restore" && test ! -e "$root/deployed.aecompare.restore" || { echo 'Staged restore exists; refusing' >&2; exit 4; }
archive="$trial.restored.$(date +%s)"
test ! -e "$archive"
cp -p "$trial/previous.plugin" "$target.aecompare.restore"
cp "$trial/previous.plugin" "$root/deployed.aecompare.restore"
chmod 644 "$root/deployed.aecompare.restore"
'''+r.STOP+r'''
rm -f "$compare" "$native"
mv "$target.aecompare.restore" "$target"
mv "$root/deployed.aecompare.restore" "$root/deployed.plugin"
cmp -s "$target" "$trial/previous.plugin"
cmp -s "$target" "$root/deployed.plugin"
mv "$trial" "$archive"
'''+r.RESTART+"echo 'Exact unpaced/v4 camera plugin restored (existing arms unchanged); persistent flags and original recovery backups unchanged.'\n"

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("command",choices=("install","baseline","native","off","status","fetch","restore"))
    ap.add_argument("--host",default="127.0.0.1")
    ap.add_argument("--port",type=int,default=2222)
    args=ap.parse_args()
    ssh=["ssh","-o","HostKeyAlgorithms=+ssh-rsa","-o","PubkeyAcceptedAlgorithms=+ssh-rsa","-p",str(args.port),"root@"+args.host]
    def run(s,data=None,capture=False):
        return subprocess.run(ssh+[GUARD+s],input=data,check=True,stdout=subprocess.PIPE if capture else None).stdout
    if args.command=="install":
        p=HERE/"out/H6ISP.mediacapture"
        if not p.is_file():raise ValueError("Run ./build.sh first")
        new=p.read_bytes()
        common=r.MARKERS+(r.NEW_MARKER,b"[mode-switch-v1]",b"[mode-switch-warm-v2]",b"[mode-switch-drain-v4]",b"[unpaced-switch-v1]")
        if new[:4]!=b"\xce\xfa\xed\xfe" or not all(m in new for m in common+(MARKER,)) or b"[native-cadence-v1]" in new or b"[unpaced-isolation-v1]" in new:
            raise ValueError("Wrong AE compare build")
        old=run(INSTALL_GUARD+'cat "$target"\n',capture=True)
        if old[:4]!=b"\xce\xfa\xed\xfe" or not all(m in old for m in common) or MARKER in old or b"[native-cadence-v1]" in old or b"[unpaced-isolation-v1]" in old:
            raise ValueError("Only exact unpaced/v4 camera baseline supported")
        d=HERE/"checkpoints"/datetime.now().strftime("%Y%m%d-%H%M%S-%f")
        d.mkdir(parents=True,mode=0o700)
        with (d/"H6ISP.mediacapture").open("xb") as f:f.write(old)
        (d/"H6ISP.mediacapture").chmod(0o600)
        print("Stable Mac checkpoint:",d,"SHA-256",hashlib.sha256(old).hexdigest())
        s,data=install_script(old,new);run(s,data)
    elif args.command=="baseline":run(BASELINE)
    elif args.command=="native":run(NATIVE)
    elif args.command=="off":run(OFF)
    elif args.command=="restore":run(RESTORE)
    elif args.command=="status":run(STATUS)
    else:
        data=run(FETCH,capture=True)
        path=HERE/("ae-compare-v1-"+datetime.now().strftime("%Y%m%d-%H%M%S-%f")+".log")
        with path.open("xb") as f:f.write(data)
        print("Saved",path)
if __name__=="__main__":
    try:main()
    except subprocess.CalledProcessError as e:sys.exit(e.returncode)
    except (OSError,ValueError) as e:print("ERROR:",e,file=sys.stderr);sys.exit(1)
