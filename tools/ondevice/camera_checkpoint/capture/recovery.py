#!/usr/bin/env python3
"""SkeuSE camera recovery: checkpoint current device files, then deploy stable paced code."""
import argparse
from datetime import datetime
import hashlib
import pathlib
import plistlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = "/Library/SkeuSECameraRecovery-v1"
TARGET = "/System/Library/MediaCapture/H6ISP.mediacapture"
CFG = "/System/Library/Frameworks/MediaToolbox.framework/N69/AVCaptureSession.plist"
VERSION = "/System/Library/CoreServices/SystemVersion.plist"
AVE = "/System/Library/VideoEncoders/H264H2.videoencoder"
AVE_DIR = "/Library/SkeuSEAVETrial-v1"
AVE_PLIST = "/Library/LaunchDaemons/com.skeuse.avetrial.plist"
BASE_FLAGS = ("skeuse_camera_nativecfg", "skeuse_camera_fullstream", "skeuse_camera_yuvphoto",
              "skeuse_camera_photo_rate_native", "skeuse_camera_fast", "skeuse_camera_pace", "skeuse_camera_yuvvideo")
HDR_FLAG = "skeuse_nativehdr_bracket_enabled"
WIDE_FLAG = "skeuse_video_native_widescreen"
TRACE_FLAG = "skeuse_nativehdr_trace"
ALL_FLAGS = BASE_FLAGS + (HDR_FLAG, WIDE_FLAG, TRACE_FLAG, "skeuse_camera_native12",
                         "skeuse_camera_photo_rate20", "skeuse_video_legacy_pace",
                         "skeuse_video_pacing_v3_phase", "skeuse_video_sensor_catalog", "skeuse_video_wide_fov")
MARKERS = (b"[native-bracket-v1]", b"[native-still-isolate-v1]", b"[video-fov-v1]",
           b"[video-sensor-catalog-v1]", b"[native-widescreen-v1]", b"video-v3 start")
NEW_MARKER = b"[camera-recovery-v1]"
GUARD = f'''
set -e
model="$(sysctl -n hw.model | tr '[:upper:]' '[:lower:]')"
case "$model" in n69ap|n69uap) ;; *) echo "Wrong hardware: $model" >&2; exit 2;; esac
root='{ROOT}'
target='{TARGET}'
cfg='{CFG}'
version='{VERSION}'
ave='{AVE}'
ave_dir='{AVE_DIR}'
ave_plist='{AVE_PLIST}'
flags="$root/flags"
logs="$root/logs"
bak="$root/backup"
stage="$root/staged"
'''
RESTART = '''
killall mediaserverd 2>/dev/null || true
launchctl start com.apple.mediaserverd 2>/dev/null || true
'''
STOP = 'killall Camera 2>/dev/null || true\n'
SNAPSHOT = r'''
test -s "$target" && test -s "$cfg" && test -s "$version" || { echo 'Missing device files' >&2; exit 4; }
printf 'SKEUSE_CAMERA_SNAPSHOT_1\n'
for p in "$target" "$cfg" "$version"; do wc -c < "$p" | tr -d ' '; done
cat "$target" "$cfg" "$version"
'''
NO_REQUESTS = r'''
for f in /private/var/tmp/skeuse_hdr_camera_armed /private/var/tmp/skeuse_hdr_camera_request /private/var/tmp/skeuse_hdr_bracket_target; do
    test ! -e "$f" || { echo "Volatile capture experiment active: $f; refusing" >&2; exit 4; }
done
'''
MANAGED = r'''
test -s "$root/installed" && test -s "$root/deployed.plugin" && test -s "$root/hdr-off.plist" && test -s "$root/hdr-on.plist" && test -s "$bak/version" || { echo 'Recovery package not fully installed; refusing' >&2; exit 4; }
cmp -s "$version" "$bak/version" || { echo 'OS version changed; refusing' >&2; exit 4; }
grep -a -F -q '[camera-recovery-v1]' "$target" && cmp -s "$target" "$root/deployed.plugin" || { echo 'Active plugin changed; refusing' >&2; exit 4; }
if ! cmp -s "$cfg" "$root/hdr-off.plist" && ! cmp -s "$cfg" "$root/hdr-on.plist"; then echo 'Capture plist changed; refusing' >&2; exit 4; fi
'''
STATUS = r'''
echo '=== Camera recovery ==='
sysctl hw.model hw.machine
ls -l "$target" "$cfg" 2>/dev/null || true
if grep -a -F -q '[camera-recovery-v1]' "$target"; then echo 'Recovery plugin installed'; else echo 'Recovery plugin NOT installed'; fi
if [ -s "$root/installed" ]; then echo 'Persistent recovery transaction complete'; else echo 'No completed recovery transaction'; fi
if [ -s "$root/hdr-off.plist" ] && cmp -s "$cfg" "$root/hdr-off.plist"; then echo 'Capture plist: HDR off';
elif [ -s "$root/hdr-on.plist" ] && cmp -s "$cfg" "$root/hdr-on.plist"; then echo 'Capture plist: HDR on'; else echo 'Capture plist: not managed'; fi
'''
STATUS += '\n'.join(f'if [ -e "$flags/{f}" ]; then echo "{f} on"; else echo "{f} off"; fi' for f in BASE_FLAGS+(HDR_FLAG,WIDE_FLAG,TRACE_FLAG)) + '\n'
STATUS += r'''
echo '=== Existing AVE hardware encoder (read-only) ==='
if grep -a -F -q '[avetrial]' "$ave"; then echo 'AVE bridge plugin present'; else echo 'AVE bridge plugin not detected'; fi
ls -ld "$ave_dir" "$ave_dir/original.videoencoder" "$ave_plist" "$ave_dir/run/encoder.sock" 2>/dev/null || true
launchctl list | grep -E 'com.skeuse.avetrial|com.apple.mediaserverd' || true
echo '=== Recovery backups/logs ==='
ls -l "$bak" "$logs" 2>/dev/null || true
'''
LOGS = STATUS + r'''
for p in "$logs/skeuse_h6isp.log" "$logs/skeuse_nativehdr.log" /private/var/tmp/skeuse_h6isp.log "$ave_dir/run/plugin.log" "$ave_dir/run/daemon.log" "$ave_dir/run/daemon.err"; do
    if [ -f "$p" ]; then echo "=== $p ==="; tail -n 2500 "$p"; fi
done
'''

def checked_config(raw):
    """Exactly the verified 12MP layout; preserve all other plist keys."""
    p = plistlib.loads(raw)
    rear = [d for d in p["AVCaptureDevices"] if d.get("position")==1 and d.get("mediaType")=="vide"]
    if len(rear)!=1:
        raise ValueError("Expected exactly one rear video device")
    d=rear[0]
    opt=d["AVCaptureSessionPresetPhoto"]["LiveSourceOptions"]
    for name in ("Capture","Sensor","Preview"):
        v=opt[name]
        if (v["Width"],v["Height"]) != (4032,3024):
            raise ValueError(f"Unexpected {name} geometry; expected existing 4032x3024, refusing")
    fmt=[v for v in d["formats"] if (v.get("Width"),v.get("Height")) in ((3264,2448),(4032,3024))]
    if len(fmt)!=1 or (fmt[0]["Width"],fmt[0]["Height"])!=(4032,3024):
        raise ValueError("Existing advertised still format is not the verified 12MP format")
    if type(d["hdrSupported"]) is not bool or type(opt["HDR"]) is not bool:
        raise ValueError("Unexpected HDR fields")
    original_hdr=(d["hdrSupported"],opt["HDR"])
    variants=[]
    for on in (False,True):
        if original_hdr == (on,on):
            variants.append(raw)
        else:
            d["hdrSupported"]=on
            opt["HDR"]=on
            variants.append(plistlib.dumps(p,fmt=plistlib.FMT_BINARY,sort_keys=False))
    return tuple(variants)

def parse_snapshot(raw):
    pieces=raw.split(b"\n",4)
    if len(pieces)!=5 or pieces[0]!=b"SKEUSE_CAMERA_SNAPSHOT_1":
        raise ValueError("Unexpected SSH snapshot header")
    sizes=list(map(int,pieces[1:4]))
    if any(n<1 or n>4*1024*1024 for n in sizes) or len(pieces[4])!=sum(sizes):
        raise ValueError("Incomplete device snapshot")
    a,b,c=sizes
    return pieces[4][:a],pieces[4][a:a+b],pieces[4][a+b:a+b+c]

def verify_original(plugin, cfg, version):
    v=plistlib.loads(version)
    if (v.get("ProductVersion"),v.get("ProductBuildVersion"))!=("6.1.4","10B350"):
        raise ValueError("Expected iOS 6.1.4 / 10B350")
    if plugin[:4]!=b"\xce\xfa\xed\xfe" or not all(m in plugin for m in MARKERS) or NEW_MARKER in plugin:
        raise ValueError("Unexpected active plugin; only prior widescreen/cadence trials supported")
    return checked_config(cfg)

def local_checkpoint(files):
    # Local computer also retains exact pre-recovery files; do not overwrite.
    d=HERE/"recovery-backups"/datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    d.mkdir(parents=True,mode=0o700)
    for name,data in zip(("H6ISP.mediacapture","AVCaptureSession.plist","SystemVersion.plist"),files):
        path=d/name
        with path.open("xb") as f:f.write(data)
        path.chmod(0o600)
        print(name,hashlib.sha256(data).hexdigest())
    print("Local pre-recovery checkpoint:",d)
    return d

def install_script(original, cfg, version, new, off, on):
    # All bytes in this script are supplied by the local computer; compare device
    # snapshots before changing anything to detect modifications between reads.
    payloads=(("expected.plugin",original),("expected.cfg",cfg),("expected.version",version),
              ("deployed.plugin",new),("hdr-off.plist",off),("hdr-on.plist",on))
    s=NO_REQUESTS+r'''
test ! -e "$root" || { echo 'Recovery directory already exists; refusing to overwrite backups' >&2; exit 4; }
test ! -e "$target.recovery.new" && test ! -e "$cfg.recovery.new" || { echo 'Existing staged system files; refusing' >&2; exit 4; }
'''
    for f in ALL_FLAGS:
        s+=f'test ! -e /private/var/tmp/{f} || {{ echo "Existing legacy flag {f}; refusing" >&2; exit 4; }}\n'
    s+=r'''
mkdir -m 755 "$root"
mkdir -m 700 "$bak" "$stage"
mkdir -m 755 "$flags" "$logs"
chown root:wheel "$root" "$bak" "$stage" "$flags" "$logs"
'''
    for name,data in payloads:
        s+=f'dd bs=1 count={len(data)} of="$stage/{name}" 2>/dev/null\n'
        s+=f'test "$(wc -c < "$stage/{name}" | tr -d " ")" = "{len(data)}"\n'
    s+=r'''
cmp -s "$target" "$stage/expected.plugin" && cmp -s "$cfg" "$stage/expected.cfg" && cmp -s "$version" "$stage/expected.version" || { echo 'Device changed after snapshot; refusing' >&2; exit 4; }
grep -a -F -q '[camera-recovery-v1]' "$stage/deployed.plugin"
cp -p "$target" "$bak/plugin"
cp -p "$cfg" "$bak/config"
cp -p "$version" "$bak/version"
cmp -s "$target" "$bak/plugin"
cmp -s "$cfg" "$bak/config"
mv "$stage/deployed.plugin" "$root/deployed.plugin"
mv "$stage/hdr-off.plist" "$root/hdr-off.plist"
mv "$stage/hdr-on.plist" "$root/hdr-on.plist"
chmod 644 "$root/deployed.plugin" "$root/hdr-off.plist" "$root/hdr-on.plist"
for p in "$logs/skeuse_h6isp.log" "$logs/skeuse_nativehdr.log"; do
    touch "$p"
    chown mobile:mobile "$p"
    chmod 640 "$p"
done
# Stage both target files before changing either; preserve original metadata in
# the persistent backup. On ordinary command failure, revert the pair.
cp "$root/deployed.plugin" "$target.recovery.new"
cp "$root/hdr-off.plist" "$cfg.recovery.new"
chown root:wheel "$target.recovery.new" "$cfg.recovery.new"
chmod 755 "$target.recovery.new"
chmod 644 "$cfg.recovery.new"
replaced=0
cleanup() {
    rc=$?
    trap - EXIT
    if [ "$rc" != 0 ] && [ "$replaced" = 1 ]; then
        echo 'Recovery interrupted; attempting byte-exact pre-recovery rollback' >&2
        if cp -p "$bak/plugin" "$target.recovery.rollback" && cp -p "$bak/config" "$cfg.recovery.rollback" &&
           mv -f "$target.recovery.rollback" "$target" && mv -f "$cfg.recovery.rollback" "$cfg"; then
            rm -f "$root/installed" "$target.recovery.new" "$cfg.recovery.new"
''' + RESTART + r'''
        else echo 'Rollback failed: stop, do not open Camera; retain backups' >&2; fi
    fi
    exit "$rc"
}
trap cleanup EXIT
''' + STOP + r'''
replaced=1
mv "$target.recovery.new" "$target"
mv "$cfg.recovery.new" "$cfg"
cmp -s "$target" "$root/deployed.plugin"
cmp -s "$cfg" "$root/hdr-off.plist"
'''
    for f in BASE_FLAGS:
        s+=f'touch "$flags/{f}"\nchmod 644 "$flags/{f}"\n'
    s+=r'''
echo 'complete' > "$root/installed"
''' + RESTART + r'''
replaced=0
echo 'Recovered native 12MP and paced narrow NV12 video; HDR off, wide off. Previous files preserved.'
'''
    return s,b"".join(data for _,data in payloads)

def mode_script(cmd):
    s=MANAGED+NO_REQUESTS
    if cmd in ("hdr-on","hdr-off"):
        variant=cmd
        s+=f'''
test ! -e "$cfg.recovery.mode" || {{ echo 'Existing staged mode change; refusing' >&2; exit 4; }}
cp "$root/{variant}.plist" "$cfg.recovery.mode"
chown root:wheel "$cfg.recovery.mode"
chmod 644 "$cfg.recovery.mode"
'''+STOP
        # Arm BEFORE enabling plist, disarm AFTER disabling plist; always restart
        # before reopening Camera. Exact original off/on variants are retained.
        if cmd=="hdr-on":s+='rm -f /private/var/tmp/skeuse_metadata_ring_v1 /private/var/tmp/skeuse_metadata_warm_v1 /private/var/tmp/skeuse_metadata_hdr_v1 "$flags/skeuse_metadata_hdr_required"\n'
        if cmd=="hdr-on":s+=f'touch "$flags/{HDR_FLAG}"\nchmod 644 "$flags/{HDR_FLAG}"\n'
        s+='mv "$cfg.recovery.mode" "$cfg"\n'
        if cmd=="hdr-off":s+=f'rm -f "$flags/{HDR_FLAG}" /private/var/tmp/skeuse_metadata_hdr_v1 "$flags/skeuse_metadata_hdr_required"\n'
        s+=f'cmp -s "$cfg" "$root/{variant}.plist"\n'
    else:
        flag=WIDE_FLAG if cmd in ("wide","narrow") else TRACE_FLAG
        s+=STOP
        if cmd in ("wide","trace-on"):s+=f'touch "$flags/{flag}"\nchmod 644 "$flags/{flag}"\n'
        else:s+=f'rm -f "$flags/{flag}"\n'
    return s+RESTART+f'echo "Recovery mode: {cmd}"\n'

RESTORE = r'''
test -s "$bak/plugin" && test -s "$bak/config" && test -s "$bak/version" || { echo 'Verified recovery backup not available; refusing' >&2; exit 4; }
cmp -s "$version" "$bak/version" || { echo 'OS version changed; refusing' >&2; exit 4; }
if ! cmp -s "$target" "$bak/plugin" && ! cmp -s "$target" "$root/deployed.plugin"; then echo 'Unexpected active plugin; refusing restore' >&2; exit 4; fi
if ! cmp -s "$cfg" "$bak/config" && ! cmp -s "$cfg" "$root/hdr-off.plist" && ! cmp -s "$cfg" "$root/hdr-on.plist"; then echo 'Unexpected capture config; refusing restore' >&2; exit 4; fi
test ! -e "$target.recovery.restore" && test ! -e "$cfg.recovery.restore" || { echo 'Staged restore exists; refusing' >&2; exit 4; }
archive="$root.restored.$(date +%s)"
test ! -e "$archive"
cp -p "$bak/plugin" "$target.recovery.restore"
cp -p "$bak/config" "$cfg.recovery.restore"
'''+STOP+r'''
mv "$target.recovery.restore" "$target"
mv "$cfg.recovery.restore" "$cfg"
cmp -s "$target" "$bak/plugin"
cmp -s "$cfg" "$bak/config"
mv "$root" "$archive"
'''+RESTART+r'''
echo "Exact post-crash pre-recovery files restored; all recovery flags inactive. Archived $archive."
echo 'WARNING: pre-recovery plugin is the previously crashed trial, not a factory or known-stable backup.'
'''

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("command",choices=("status","install","hdr-on","hdr-off","wide","narrow","trace-on","trace-off","fetch","restore"))
    ap.add_argument("--host",default="127.0.0.1")
    ap.add_argument("--port",type=int,default=2222)
    args=ap.parse_args()
    ssh=["ssh","-o","HostKeyAlgorithms=+ssh-rsa","-o","PubkeyAcceptedAlgorithms=+ssh-rsa","-p",str(args.port),"root@"+args.host]
    def run(script,payload=None,capture=False):
        return subprocess.run(ssh+[GUARD+script],input=payload,check=True,stdout=subprocess.PIPE if capture else None).stdout
    if args.command=="install":
        p=HERE/"out/H6ISP.mediacapture"
        if not p.is_file():raise ValueError("Run ./build.sh on your Mac first")
        new=p.read_bytes()
        if new[:4]!=b"\xce\xfa\xed\xfe" or not all(m in new for m in MARKERS+(NEW_MARKER,)) or b"[native-cadence-v1]" in new:
            raise ValueError("Wrong build; expected stable paced recovery plugin")
        original,cfg,version=parse_snapshot(run(SNAPSHOT,capture=True))
        local_checkpoint((original,cfg,version))
        off,on=verify_original(original,cfg,version)
        body,payload=install_script(original,cfg,version,new,off,on)
        run(body,payload)
    elif args.command=="status":run(STATUS)
    elif args.command=="fetch":
        data=run(LOGS,capture=True)
        path=HERE/("camera-recovery-"+datetime.now().strftime("%Y%m%d-%H%M%S-%f")+".log")
        with path.open("xb") as f:f.write(data)
        print("Saved",path)
    elif args.command=="restore":run(RESTORE)
    else:run(mode_script(args.command))

if __name__=="__main__":
    try:main()
    except subprocess.CalledProcessError as e:sys.exit(e.returncode)
    except (OSError,ValueError,KeyError,TypeError,plistlib.InvalidFileException) as e:
        print("ERROR:",e,file=sys.stderr)
        sys.exit(1)
