#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""One read-only Poseidon buffer-pool catalogue query per rear photo session."""
import argparse, hashlib, pathlib, subprocess, sys
from datetime import datetime
import recovery as r
import exposure as a
import readback as u

HERE=pathlib.Path(__file__).resolve().parent
MARKER=b"[metadata-pool-v1]"
GUARD=r.GUARD+r'''
trial="$root/metadata-pool-v1"
prior="$root/ae-readback-v1"
compare=/private/var/tmp/skeuse_ae_compare_v1
native=/private/var/tmp/skeuse_ae_native_v1
bias=/private/var/tmp/skeuse_ae_readback_bias_v1
params=/private/var/tmp/skeuse_ae_readback_params_v1
pool=/private/var/tmp/skeuse_metadata_pool_v1
firmware=/System/Library/MediaCapture/H6ISP/adc-poseidon.bin
'''
EXPERIMENT=u.EXPERIMENT+r'''
test ! -e "$bias" && test ! -e "$params" || { echo 'Disarm AE readback with python3 readback.py off in the prior folder; refusing' >&2; exit 4; }
'''
PRIOR=r'''
test -s "$prior/installed" && test -s "$prior/trial.plugin" && grep -a -F -q '[ae-readback-v1]' "$prior/trial.plugin" || { echo 'Prior readback backup missing; refusing' >&2; exit 4; }
if grep -a -F -q '[metadata-pool-v1]' "$prior/trial.plugin"; then echo 'Unexpected prior backup; refusing' >&2; exit 4; fi
'''
INSTALL_GUARD=r.MANAGED+r.NO_REQUESTS+EXPERIMENT+PRIOR+r'''
cmp -s "$target" "$prior/trial.plugin" || { echo 'Expected exact previous AE readback plugin; refusing' >&2; exit 4; }
test ! -e "$trial" && test ! -e "$pool" || { echo 'Existing metadata trial/arm; refusing' >&2; exit 4; }
test ! -e "$target.metapool.new" && test ! -e "$root/deployed.metapool.new" || { echo 'Staging files already present; refusing' >&2; exit 4; }
'''
INSTALLED=r.MANAGED+r.NO_REQUESTS+PRIOR+r'''
test -s "$trial/installed" && test -s "$trial/previous.plugin" && test -s "$trial/trial.plugin" || { echo 'Pool trial backup missing; refusing' >&2; exit 4; }
cmp -s "$trial/previous.plugin" "$prior/trial.plugin" && cmp -s "$target" "$trial/trial.plugin" && grep -a -F -q '[metadata-pool-v1]' "$target" || { echo 'Unexpected active or prior plugin; refusing' >&2; exit 4; }
'''
def install_script(old,new):
    s,payload=a.install_script(old,new)
    s=s.replace(a.INSTALL_GUARD,INSTALL_GUARD,1).replace("aecompare","metapool")
    s=s.replace("grep -a -F -q '[ae-compare-v1]' \"$trial/trial.plugin\"","grep -a -F -q '[metadata-pool-v1]' \"$trial/trial.plugin\"")
    s=s.replace("AE comparison installed with existing highlight bias; diagnostics off. Video, v4 arms and backups unchanged.","Metadata pool trial installed DISARMED. Existing AE/video/HDR settings unchanged.")
    return s,payload

ARM=INSTALLED+EXPERIMENT+r.STOP+r'''
touch "$pool"
chmod 644 "$pool"
'''+r.RESTART+"echo 'One read-only catalogue GET per eligible rear-photo session. Close Camera after the sample.'\n"
OFF=INSTALLED+r.STOP+'rm -f "$pool"\n'+r.RESTART+"echo 'Metadata pool query off; existing AE settings preserved.'\n"
STATUS=r.STATUS+r'''
echo '=== Metadata pool trial ==='
if grep -a -F -q '[metadata-pool-v1]' "$target"; then echo 'Metadata pool plugin installed'; fi
if [ -e "$pool" ]; then echo 'Pool catalogue armed'; else echo 'Pool catalogue disarmed'; fi
if [ -e "$native" ]; then echo 'Native AE requested'; else echo 'Baseline AE requested'; fi
ls -l "$trial" 2>/dev/null || true
'''
FETCH=STATUS+r'''
if [ -f "$logs/skeuse_h6isp.log" ]; then
    grep -E '\[metadata-pool-v1\]|\[ae-compare-v1\]|sel 31 \(GetSensorConfigInfo' "$logs/skeuse_h6isp.log" | tail -n 250 || true
fi
'''
RESTORE=r.NO_REQUESTS+PRIOR+r'''
test -s "$root/installed" && test -s "$bak/version" && test -s "$trial/previous.plugin" && test -s "$trial/trial.plugin" || { echo 'Missing rollback; refusing' >&2; exit 4; }
cmp -s "$version" "$bak/version" || { echo 'OS changed; refusing' >&2; exit 4; }
if ! cmp -s "$cfg" "$root/hdr-off.plist" && ! cmp -s "$cfg" "$root/hdr-on.plist"; then echo 'Capture plist changed; refusing' >&2; exit 4; fi
cmp -s "$trial/previous.plugin" "$prior/trial.plugin" || { echo 'Prior backup changed; refusing' >&2; exit 4; }
grep -a -F -q '[metadata-pool-v1]' "$trial/trial.plugin"
for f in "$target" "$root/deployed.plugin"; do
    if ! cmp -s "$f" "$trial/previous.plugin" && ! cmp -s "$f" "$trial/trial.plugin"; then echo "Unexpected content $f; refusing" >&2; exit 4; fi
done
test ! -e "$target.metapool.restore" && test ! -e "$root/deployed.metapool.restore" || { echo 'Staged restore exists; refusing' >&2; exit 4; }
archive="$trial.restored.$(date +%s)"
test ! -e "$archive"
cp -p "$trial/previous.plugin" "$target.metapool.restore"
cp "$trial/previous.plugin" "$root/deployed.metapool.restore"
chmod 644 "$root/deployed.metapool.restore"
'''+r.STOP+r'''
rm -f "$pool"
mv "$target.metapool.restore" "$target"
mv "$root/deployed.metapool.restore" "$root/deployed.plugin"
cmp -s "$target" "$trial/previous.plugin"
cmp -s "$target" "$root/deployed.plugin"
mv "$trial" "$archive"
'''+r.RESTART+"echo 'Exact prior AE readback plugin restored; AE/HDR/video settings unchanged.'\n"

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("command",choices=("install","arm","off","status","fetch","restore"))
    p.add_argument("--host",default="127.0.0.1")
    p.add_argument("--port",type=int,default=2222)
    args=p.parse_args()
    ssh=["ssh","-o","HostKeyAlgorithms=+ssh-rsa","-o","PubkeyAcceptedAlgorithms=+ssh-rsa","-p",str(args.port),"root@"+args.host]
    def run(s,data=None,capture=False):
        return subprocess.run(ssh+[GUARD+s],input=data,check=True,stdout=subprocess.PIPE if capture else None).stdout
    if args.command=="install":
        f=HERE/"out/H6ISP.mediacapture"
        if not f.is_file():raise ValueError("Run ./build.sh on Mac first")
        new=f.read_bytes()
        common=r.MARKERS+(r.NEW_MARKER,b"[mode-switch-v1]",b"[mode-switch-warm-v2]",b"[mode-switch-drain-v4]",b"[unpaced-switch-v1]",b"[ae-compare-v1]",u.MARKER)
        if new[:4]!=b"\xce\xfa\xed\xfe" or not all(m in new for m in common+(MARKER,)):
            raise ValueError("Wrong metadata pool build")
        snapshot=run(INSTALL_GUARD+'cat "$firmware" "$target"\n',capture=True)
        fw,old=snapshot[:u.SIZE],snapshot[u.SIZE:]
        if len(fw)!=u.SIZE or hashlib.sha256(fw).hexdigest()!=u.SHA:raise ValueError("Firmware SHA mismatch; no changes")
        if old[:4]!=b"\xce\xfa\xed\xfe" or MARKER in old or not all(m in old for m in common):
            raise ValueError("Not exact prior readback build")
        d=HERE/"checkpoints"/datetime.now().strftime("%Y%m%d-%H%M%S-%f")
        d.mkdir(parents=True,mode=0o700)
        f=d/"H6ISP.mediacapture"
        with f.open("xb") as out:out.write(old)
        f.chmod(0o600)
        print("Verified Poseidon SHA-256",u.SHA)
        print("Prior plugin checkpoint:",d,hashlib.sha256(old).hexdigest())
        s,payload=install_script(old,new)
        run(s,payload)
    elif args.command=="fetch":
        data=run(FETCH,capture=True)
        f=HERE/("metadata-pool-v1-"+datetime.now().strftime("%Y%m%d-%H%M%S-%f")+".log")
        with f.open("xb") as out:out.write(data)
        print("Saved",f)
    else:
        run({"arm":ARM,"off":OFF,"status":STATUS,"restore":RESTORE}[args.command])
if __name__=="__main__":
    try:main()
    except subprocess.CalledProcessError as e:sys.exit(e.returncode)
    except (OSError,ValueError) as e:print("ERROR:",e,file=sys.stderr);sys.exit(1)
