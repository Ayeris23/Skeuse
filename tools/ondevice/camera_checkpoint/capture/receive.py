#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Continuous exact-frame rear Photo metadata receiver."""
import argparse, hashlib, pathlib, subprocess, sys
from datetime import datetime
import recovery as r
import exposure as a
import readback as u
import pool as prior_pool
PRIOR_MARKER=b"[metadata-continuous-v1.5]"

HERE=pathlib.Path(__file__).resolve().parent
MARKER=b"[metadata-continuous-v1.6]"
GUARD=r.GUARD+r'''
trial="$root/metadata-continuous-v1.6"
prior="$root/metadata-continuous-v1.5"
compare=/private/var/tmp/skeuse_ae_compare_v1
native=/private/var/tmp/skeuse_ae_native_v1
bias=/private/var/tmp/skeuse_ae_readback_bias_v1
params=/private/var/tmp/skeuse_ae_readback_params_v1
pool=/private/var/tmp/skeuse_metadata_pool_v1
alloc=/private/var/tmp/skeuse_metadata_alloc_v1
receive=/private/var/tmp/skeuse_metadata_receive_v1
still=/private/var/tmp/skeuse_metadata_still_v1
probe=/private/var/tmp/skeuse_metadata_probe_v1
dense=/private/var/tmp/skeuse_metadata_dense_v1
tight=/private/var/tmp/skeuse_metadata_tight_v1
sustain=/private/var/tmp/skeuse_metadata_sustain_v1
duplex=/private/var/tmp/skeuse_metadata_duplex_v1
rolling=/private/var/tmp/skeuse_metadata_rolling_v1
gain=/private/var/tmp/skeuse_metadata_gain_v1
ring=/private/var/tmp/skeuse_metadata_ring_v1
warm=/private/var/tmp/skeuse_metadata_warm_v1
hdrmeta=/private/var/tmp/skeuse_metadata_hdr_v1
fast=/private/var/tmp/skeuse_camera_fast_switch_v4
drain=/private/var/tmp/skeuse_camera_drain_switch_v4
firmware=/System/Library/MediaCapture/H6ISP/adc-poseidon.bin
'''
EXPERIMENT=prior_pool.EXPERIMENT+r''' 
test ! -e "$pool" || { echo 'Disarm pool query with python3 pool.py off in the prior folder; refusing' >&2; exit 4; }
'''
PRIOR=r'''
test -s "$prior/installed" && test -s "$prior/trial.plugin" && grep -a -F -q '[metadata-continuous-v1.5]' "$prior/trial.plugin" || { echo 'Prior continuous v1.5 backup missing; refusing' >&2; exit 4; }
if grep -a -F -q '[metadata-continuous-v1.6]' "$prior/trial.plugin"; then echo 'Unexpected prior backup; refusing' >&2; exit 4; fi
'''
INSTALL_GUARD=r.MANAGED+r.NO_REQUESTS+EXPERIMENT+PRIOR+r'''
cmp -s "$target" "$prior/trial.plugin" || { echo 'Expected exact previous continuous v1.5 plugin; refusing' >&2; exit 4; }
test ! -e "$ring" && test ! -e "$warm" && test ! -e "$hdrmeta" && test ! -e "$trial" && test ! -e "$alloc" && test ! -e "$receive" && test ! -e "$still" && test ! -e "$probe" && test ! -e "$dense" && test ! -e "$tight" && test ! -e "$sustain" && test ! -e "$duplex" && test ! -e "$rolling" && test ! -e "$gain" || { echo 'Existing metadata trial/arm; refusing' >&2; exit 4; }
test ! -e "$target.metacontinuous16.new" && test ! -e "$root/deployed.metacontinuous16.new" || { echo 'Staging files already present; refusing' >&2; exit 4; }
'''
INSTALLED=r.MANAGED+r.NO_REQUESTS+PRIOR+r'''
test -s "$trial/installed" && test -s "$trial/previous.plugin" && test -s "$trial/trial.plugin" || { echo 'Receive trial backup missing; refusing' >&2; exit 4; }
cmp -s "$trial/previous.plugin" "$prior/trial.plugin" && grep -a -F -q '[metadata-continuous-v1.6]' "$target" || { echo 'Unexpected prior plugin; refusing' >&2; exit 4; }
if cmp -s "$target" "$trial/trial.plugin"; then
    :
else
    nativehdr=/Library/SkeuSEHDRNative-v1
    test -s "$nativehdr/installed" && test -f "$nativehdr/enabled" &&
        cmp -s "$nativehdr/previous.plugin" "$trial/trial.plugin" &&
        cmp -s "$nativehdr/trial.plugin" "$target" &&
        cmp -s "$nativehdr/media.plist" /System/Library/LaunchDaemons/com.apple.mediaserverd.plist &&
        cmp -s "$nativehdr/expected.dylib" "$nativehdr/libSkeuSEHDRCompat.dylib" &&
        grep -a -F -q '[native-hdr-gains-v1]' "$target" ||
        { echo 'Unexpected active plugin or incomplete native HDR install; refusing' >&2; exit 4; }
fi
'''
def install_script(old,new):
    s,payload=a.install_script(old,new)
    s=s.replace(a.INSTALL_GUARD,INSTALL_GUARD,1).replace("aecompare","metacontinuous16")
    s=s.replace("grep -a -F -q '[ae-compare-v1]' \"$trial/trial.plugin\"","grep -a -F -q '[metadata-continuous-v1.6]' \"$trial/trial.plugin\"")
    s=s.replace("AE comparison installed with existing highlight bias; diagnostics off. Video, v4 arms and backups unchanged.","Continuous metadata installed DISARMED. Existing AE/video/HDR settings unchanged.")
    return s,payload

NO_OLD_META=r'''
test ! -e "$alloc" && test ! -e "$receive" && test ! -e "$still" && test ! -e "$probe" && test ! -e "$dense" && test ! -e "$tight" && test ! -e "$sustain" && test ! -e "$duplex" && test ! -e "$rolling" && test ! -e "$gain" || { echo 'Previous metadata experiment active; run off first; refusing' >&2; exit 4; }
'''
RING=INSTALLED+EXPERIMENT+NO_OLD_META+r.STOP+r'''
rm -f "$warm" "$hdrmeta"
touch "$ring"
chmod 644 "$ring"
'''+r.RESTART+"echo 'Continuous rear Photo metadata enabled until off or reboot. HDR must remain off.'\n"
WARM=RING.replace(r.STOP,'''test -e "$fast" && test ! -e "$drain" || { echo 'Existing v4 fast-switch mode must be enabled; refusing' >&2; exit 4; }
'''+r.STOP,1).replace('rm -f "$warm" "$hdrmeta"','rm -f "$hdrmeta"\ntouch "$warm"\nchmod 644 "$warm"',1).replace("Continuous rear Photo metadata enabled until off or reboot.","Continuous rear Photo metadata and guarded warm switching enabled until ring/off or reboot.")
HDR_MODE=r.mode_script("hdr-on")
HDR_DISARM='rm -f /private/var/tmp/skeuse_metadata_ring_v1 /private/var/tmp/skeuse_metadata_warm_v1 /private/var/tmp/skeuse_metadata_hdr_v1 "$flags/skeuse_metadata_hdr_required"\n'
assert HDR_DISARM in HDR_MODE
HDR=INSTALLED+EXPERIMENT+NO_OLD_META+r'''
test -e "$fast" && test ! -e "$drain" || { echo 'Existing v4 fast-switch mode must be enabled; refusing' >&2; exit 4; }
'''+HDR_MODE.replace(HDR_DISARM,'''touch "$ring" "$warm" "$hdrmeta" "$flags/skeuse_metadata_hdr_required"
chmod 644 "$ring" "$warm" "$hdrmeta" "$flags/skeuse_metadata_hdr_required"
''',1).replace("Recovery mode: hdr-on","Measured native HDR enabled; continuous metadata and guarded warm switching active")
OFF=INSTALLED+r.STOP+'rm -f "$ring" "$warm" "$hdrmeta" "$alloc" "$receive" "$still" "$probe" "$dense" "$tight" "$sustain" "$duplex" "$rolling" "$gain"\n'+r.RESTART+"echo 'Metadata receive trial off; existing AE settings preserved.'\n"
STATUS=r.STATUS+r'''
echo '=== Metadata receive trial ==='
if grep -a -F -q '[metadata-continuous-v1.6]' "$target"; then echo 'Metadata receive plugin installed'; fi
if [ -e "$ring" ]; then echo 'Continuous metadata enabled'; else echo 'Continuous metadata disabled'; fi
if [ -e "$warm" ]; then echo 'Guarded warm switch enabled'; else echo 'Guarded warm switch disabled'; fi
if [ -e "$hdrmeta" ]; then echo 'Measured HDR enabled'; else echo 'Measured HDR disabled'; fi
if [ -e "$flags/skeuse_metadata_hdr_required" ]; then echo 'Verified HDR metadata required'; fi
if [ -e "$native" ]; then echo 'Native AE requested'; else echo 'Baseline AE requested'; fi
ls -l "$trial" 2>/dev/null || true
'''
FETCH=STATUS+r'''
if [ -f "$logs/skeuse_h6isp.log" ]; then
    grep -E '\[metadata-continuous-v1(\.[123456])?\]|\[metadata-hdr-v1\]|\[native-hdr-roles-v1\]|\[native-hdr-gains-v1\]|\[metadata-warm-switch-v1\]|\[mode-switch-drain-v4\]|\[mode-switch-warm-v2\]|\[mode-switch-v1\] first-published|\[preview-format-v1\]|\[h6isp\] FAIL: CMSampleBufferCreateForImageBuffer|\[metadata-receive-v2\.6\]|\[metadata-pool-v1\]|\[ae-compare-v1\]|\[mode-switch-v1\] stop-boundary|\[camtrial\] ch=|\[camtrial\] output pool|\[native-bracket-v1\]|\[nativehdr-v2\] still' "$logs/skeuse_h6isp.log" | tail -n 2500 || true
fi
if [ -f "$logs/skeuse_nativehdr.log" ]; then
    echo "=== Native HDR log (recent) ==="
    tail -n 400 "$logs/skeuse_nativehdr.log" || true
fi
'''
RESTORE=r.NO_REQUESTS+PRIOR+r'''
test ! -e "$flags/skeuse_metadata_hdr_required" || { echo 'Disable measured HDR with python3 recovery.py hdr-off before restoring; refusing' >&2; exit 4; }
test -s "$root/installed" && test -s "$bak/version" && test -s "$trial/previous.plugin" && test -s "$trial/trial.plugin" || { echo 'Missing rollback; refusing' >&2; exit 4; }
cmp -s "$version" "$bak/version" || { echo 'OS changed; refusing' >&2; exit 4; }
if ! cmp -s "$cfg" "$root/hdr-off.plist" && ! cmp -s "$cfg" "$root/hdr-on.plist"; then echo 'Capture plist changed; refusing' >&2; exit 4; fi
cmp -s "$trial/previous.plugin" "$prior/trial.plugin" || { echo 'Prior backup changed; refusing' >&2; exit 4; }
grep -a -F -q '[metadata-continuous-v1.6]' "$trial/trial.plugin"
for f in "$target" "$root/deployed.plugin"; do
    if ! cmp -s "$f" "$trial/previous.plugin" && ! cmp -s "$f" "$trial/trial.plugin"; then echo "Unexpected content $f; refusing" >&2; exit 4; fi
done
test ! -e "$target.metacontinuous16.restore" && test ! -e "$root/deployed.metacontinuous16.restore" || { echo 'Staged restore exists; refusing' >&2; exit 4; }
archive="$trial.restored.$(date +%s)"
test ! -e "$archive"
cp -p "$trial/previous.plugin" "$target.metacontinuous16.restore"
cp "$trial/previous.plugin" "$root/deployed.metacontinuous16.restore"
chmod 644 "$root/deployed.metacontinuous16.restore"
'''+r.STOP+r'''
rm -f "$ring" "$warm" "$hdrmeta" "$alloc" "$receive" "$still" "$probe" "$dense" "$tight" "$sustain" "$duplex" "$rolling" "$gain"
mv "$target.metacontinuous16.restore" "$target"
mv "$root/deployed.metacontinuous16.restore" "$root/deployed.plugin"
cmp -s "$target" "$trial/previous.plugin"
cmp -s "$target" "$root/deployed.plugin"
mv "$trial" "$archive"
'''+r.RESTART+"echo 'Exact prior continuous v1.5 plugin restored; AE/HDR/video settings unchanged.'\n"

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("command",choices=("install","ring","warm","hdr","off","status","fetch","restore"))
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
        if b"[native-hdr-gains-v1]" in new:
            raise ValueError("Use hdr_native.py install to deploy the consolidated HDR upgrade")
        common=r.MARKERS+(r.NEW_MARKER,b"[mode-switch-v1]",b"[mode-switch-warm-v2]",b"[mode-switch-drain-v4]",b"[unpaced-switch-v1]",b"[ae-compare-v1]",u.MARKER,prior_pool.MARKER)
        if new[:4]!=b"\xce\xfa\xed\xfe" or not all(m in new for m in common+(MARKER,b"[native-hdr-roles-v1]")):
            raise ValueError("Wrong metadata receive build")
        snapshot=run(INSTALL_GUARD+'cat "$firmware" "$target"\n',capture=True)
        fw,old=snapshot[:u.SIZE],snapshot[u.SIZE:]
        if len(fw)!=u.SIZE or hashlib.sha256(fw).hexdigest()!=u.SHA:raise ValueError("Firmware SHA mismatch; no changes")
        if old[:4]!=b"\xce\xfa\xed\xfe" or MARKER in old or PRIOR_MARKER not in old or not all(m in old for m in common):
            raise ValueError("Not exact prior continuous v1.5 build")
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
        f=HERE/("metadata-continuous-v1.6-"+datetime.now().strftime("%Y%m%d-%H%M%S-%f")+".log")
        with f.open("xb") as out:out.write(data)
        print("Saved",f)
    else:
        run({"ring":RING,"warm":WARM,"hdr":HDR,"off":OFF,"status":STATUS,"restore":RESTORE}[args.command])
if __name__=="__main__":
    try:main()
    except subprocess.CalledProcessError as e:sys.exit(e.returncode)
    except (OSError,ValueError) as e:print("ERROR:",e,file=sys.stderr);sys.exit(1)
