#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage, validate, install and roll back the persistent SE iOS 6 H.264 bridge."""
import argparse
import datetime
import hashlib
import pathlib
import re
import subprocess
import tempfile
import sys

REPO=pathlib.Path(__file__).resolve().parent.parent
OUT=REPO/"tools/ondevice/out/h264hw"
PLIST=REPO/"deploy/h264hw/com.skeuse.videod.plist"
D="/Library/SkeuSEVideo"
FIXTURES={
    "720":("88e9238a8b29f11a343a51d9c659ffaae78589ddeaa3e93ef884ef9e3a812de7",
           {"1":("45512798","7eb8f91b"),"60":("02a82d71","faf31fd4"),"120":("5aea192c","8dcecebe"),"240":("165de035","d84a0dff")}),
    "1080":("937b67ae1bbeb6cfb473502005f8f54eca60b5ae162fdf870c0ac4ceffadb753",
            {"1":("27220915","82fcbc99"),"60":("4f2db741","a96db62d"),"120":("b72453e3","ed511055"),"240":("ebef1ec0","f5c32ceb")}),
}
GUARD=r'''
set -e
test "$(sysctl -n hw.machine)" = 'iPhone8,4'
test -x /usr/lib/dyld64
test -s /System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64
d='/Library/SkeuSEVideo'
t='/System/Library/VideoDecoders/H264H2.videodecoder'
bin='/usr/libexec/skeuse_videod'
plist='/System/Library/LaunchDaemons/com.skeuse.videod.plist'
old='/Library/SkeuSEVideoTrial-v1'
oldplist='/Library/LaunchDaemons/com.skeuse.videotrial.plist'
test -s "$t"
hash_file() {
    line="$(sha1sum "$1")" || return 1
    set -- $line
    test "${#1}" -eq 40 || return 1
    printf '%s\n' "$1"
}
wait_socket() {
    i=0
    while [ ! -S "$1" ] && [ "$i" -lt 15 ]; do sleep 1; i=$((i+1)); done
    test -S "$1"
}
stop_production() {
    if [ -f "$plist" ]; then
        if launchctl list | grep -q 'com.skeuse.videod'; then launchctl unload "$plist"; fi
        rm -f "$plist"
    fi
    rm -f "$d/run/decoder.sock"
}
'''
PRIOR_CHECK=r'''
test -s "$d/previous.videodecoder"
test "$(hash_file "$t")" = "$(hash_file "$d/previous.videodecoder")"
'''
STAGE=r'''
# Do not change a running decoder during staging. Recognize the verified trial
# explicitly; preserve both the working trial plugin and its original backup.
if [ ! -e "$d" ]; then
    test ! -e "$plist"
    test ! -e "$bin"
    mkdir -m 755 "$d"
    mkdir -m 700 "$d/run"
    chown 501:501 "$d/run"
    cp -p "$t" "$d/previous.videodecoder"
    if [ -f "$oldplist" ]; then
        test -s "$old/original.videodecoder"
        test -S "$old/run/decoder.sock"
        cur="$(hash_file "$t")"
        known=0
        for f in "$old/H264H2.videodecoder" "$old/refine-v1.1/H264H2-refined.videodecoder"; do
            if [ -s "$f" ] && [ "$cur" = "$(hash_file "$f")" ]; then known=1; fi
        done
        test "$known" = 1
        cp -p "$old/original.videodecoder" "$d/original.videodecoder"
        cp -p "$oldplist" "$d/previous-trial.plist"
    else
        # A trial backup without its launchd job is not a recognized clean migration.
        if [ -d "$old" ]; then
            echo 'Unexpected trial state; refusing to stage blindly.'
            exit 3
        fi
        cp -p "$t" "$d/original.videodecoder"
    fi
    touch "$d/staging-managed"
else
    test -f "$d/staging-managed"
    test -s "$d/original.videodecoder"
    test -s "$d/previous.videodecoder"
    test "$(hash_file "$t")" = "$(hash_file "$d/previous.videodecoder")"
    stop_production
fi
chmod 755 "$d"
chmod 700 "$d/run"
chown 501:501 "$d/run"
rm -f "$d/approved.plugin" "$d/approved.daemon" "$d/approved.plist"
'''
START=r'''
chmod 755 "$d/skeuse_videod" "$d/H264H2.videodecoder" "$d/preflight32"
chmod 644 "$d/com.skeuse.videod.plist" "$d/avc-720p30.skv" "$d/avc-1080p30.skv"
cp -p "$d/skeuse_videod" "$bin.new"
chown root:wheel "$bin.new"
chmod 755 "$bin.new"
mv -f "$bin.new" "$bin"
cp -p "$d/com.skeuse.videod.plist" "$plist"
chown root:wheel "$plist"
chmod 644 "$plist"
launchctl load "$plist"
wait_socket "$d/run/decoder.sock"
'''
RESTART=r'''
killall mediaserverd 2>/dev/null || true
launchctl start com.apple.mediaserverd 2>/dev/null || true
'''
INSTALL=r'''
test -S "$d/run/decoder.sock"
read -r approved < "$d/approved.plugin"
read -r daemon < "$d/approved.daemon"
read -r job < "$d/approved.plist"
test "$(hash_file "$d/H264H2.videodecoder")" = "$approved"
test "$(hash_file "$bin")" = "$daemon"
test "$(hash_file "$plist")" = "$job"
if [ -f "$d/previous-trial.plist" ]; then
    test -f "$oldplist"
    test "$(hash_file "$oldplist")" = "$(hash_file "$d/previous-trial.plist")"
fi
cp -p "$d/H264H2.videodecoder" "$t.skeuse-video-new"
chown root:wheel "$t.skeuse-video-new"
chmod 755 "$t.skeuse-video-new"
test "$(hash_file "$t.skeuse-video-new")" = "$approved"
mv -f "$t.skeuse-video-new" "$t"
test "$(hash_file "$t")" = "$approved"
'''+RESTART+r'''
# Retire the test service only after the real plugin has been switched.
# Keep its binaries, original backup and an exact copy of its launchd plist.
if [ -f "$d/previous-trial.plist" ]; then
    if launchctl list | grep -q 'com.skeuse.videotrial'; then
        launchctl unload "$oldplist"
    fi
    rm -f "$oldplist"
fi
echo 'Persistent decoder installed; prior and original decoders preserved.'
'''
ROLLBACK=r'''
test -s "$d/original.videodecoder"
fallback="$d/original.videodecoder"
if [ -s "$d/previous.videodecoder" ]; then fallback="$d/previous.videodecoder"; fi
prev="$(hash_file "$fallback")"
cur="$(hash_file "$t")"
if [ "$cur" != "$prev" ]; then
    test -s "$d/H264H2.videodecoder"
    # For a live migration, rely on the approved preflight digest.
    # For a fresh rootfs install, match the staged hardware plugin instead.
    if [ -f "$d/staging-managed" ]; then
        read -r approved < "$d/approved.plugin"
    else
        approved="$(hash_file "$d/H264H2.videodecoder")"
    fi
    test "$cur" = "$approved"
fi
if [ -f "$d/previous-trial.plist" ]; then
    test -s "$old/daemon64"
    if [ -f "$oldplist" ]; then
        test "$(hash_file "$oldplist")" = "$(hash_file "$d/previous-trial.plist")"
    else
        cp -p "$d/previous-trial.plist" "$oldplist"
        chown root:wheel "$oldplist"
        chmod 644 "$oldplist"
    fi
    if ! launchctl list | grep -q 'com.skeuse.videotrial'; then
        rm -f "$old/run/decoder.sock"
        launchctl load "$oldplist"
    fi
    wait_socket "$old/run/decoder.sock"
fi
if [ "$cur" != "$prev" ]; then
    cp -p "$fallback" "$t.skeuse-video-rollback"
    chown root:wheel "$t.skeuse-video-rollback"
    chmod 755 "$t.skeuse-video-rollback"
    test "$(hash_file "$t.skeuse-video-rollback")" = "$prev"
    mv -f "$t.skeuse-video-rollback" "$t"
    test "$(hash_file "$t")" = "$prev"
'''+RESTART+r'''
fi
stop_production
rm -f "$d/approved.plugin" "$d/approved.daemon" "$d/approved.plist"
echo "Prior decoder restored: $fallback; persistent service stopped."
'''

def verify_preflight(out,size):
    expected=FIXTURES[size][1]
    samples=re.findall(r"^sample=(\d+) y=([0-9a-f]{8}) uv=([0-9a-f]{8}) MATCH$",out,re.M)
    metric=re.search(r"^result mode=direct dims=(\d+x\d+) copied=240/240 samples=4/4 elapsed=([\d.]+) fps=([\d.]+) copy_ms=([\d.]+)$",out,re.M)
    if (len(samples)!=4 or {k:(y,uv) for k,y,uv in samples}!=expected or not metric or
        metric[1]!={"720":"1280x720","1080":"1920x1080"}[size] or
        float(metric[3])<30 or "IOSurfaceClientCopyValue" in out or "PREFLIGHT PASS" not in out):
        raise RuntimeError(f"{size}p production preflight failed; live decoder unchanged")
    return float(metric[3]),float(metric[4])

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("command",choices=("preflight","install","status","logs","rollback"))
    p.add_argument("--fixtures",type=pathlib.Path,help="Directory containing the verified v1.1 synthetic SKV fixtures")
    p.add_argument("--target",default="root@127.0.0.1")
    p.add_argument("--port",type=int,default=2222)
    a=p.parse_args()
    if a.command=="preflight" and not a.fixtures:p.error("preflight requires --fixtures DIRECTORY (see docs/h264_hardware.md)")
    logdir=REPO/"work/video";logdir.mkdir(parents=True,exist_ok=True)
    logpath=logdir/f"h264hw-{a.command}-{datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')}.log"
    with tempfile.TemporaryDirectory(prefix="skvid-",dir="/tmp") as td,logpath.open("w") as log:
        opts=["-o","HostKeyAlgorithms=+ssh-rsa","-o","ConnectTimeout=10","-o","ControlMaster=auto","-o","ControlPersist=60","-o",f"ControlPath={td}/ctl"]
        ssh=["ssh","-p",str(a.port),*opts,a.target]
        def record(txt):print(txt,end="",flush=True);log.write(txt);log.flush()
        def run(script,check=True,timeout=120):
            r=subprocess.run([*ssh,script],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors="replace",timeout=timeout)
            record(r.stdout+f"\nexit={r.returncode}\n")
            if check and r.returncode:raise RuntimeError("Remote operation failed; check log before proceeding")
            return r
        def scp(files):
            r=subprocess.run(["scp","-O","-P",str(a.port),*opts,*map(str,files),f"{a.target}:{D}/"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors="replace")
            record(r.stdout+f"\nscp_exit={r.returncode}\n")
            if r.returncode:raise RuntimeError("SCP failed")
        try:
            if a.command=="preflight":
                fixture_paths=[]
                for size,(sha,_) in FIXTURES.items():
                    f=a.fixtures.resolve()/f"avc-{size}p30.skv"
                    if not f.is_file() or hashlib.sha256(f.read_bytes()).hexdigest()!=sha:
                        raise RuntimeError(f"Wrong/missing verified synthetic fixture: {f}")
                    fixture_paths.append(f)
                subprocess.run(["bash",str(REPO/"tools/build_h264hw_decoder.sh")],check=True)
                files=[OUT/"skeuse_videod",OUT/"H264H2.videodecoder",OUT/"preflight32",PLIST,*fixture_paths]
                hashes={f.name:hashlib.sha1(f.read_bytes()).hexdigest() for f in files}
                if files[0].read_bytes()[:4]!=b"\xcf\xfa\xed\xfe" or any(f.read_bytes()[:4]!=b"\xce\xfa\xed\xfe" for f in files[1:3]):
                    raise RuntimeError("Wrong built Mach-O architectures")
                run(GUARD+STAGE+PRIOR_CHECK)
                try:
                    scp(files)
                    checks="\n".join(f'test "$(hash_file "$d/{name}")" = "{sha}"' for name,sha in hashes.items())
                    run(GUARD+PRIOR_CHECK+checks+"\n"+START)
                    results=[]
                    for size in FIXTURES:
                        record(f"\n=== production {size}p direct ===\n")
                        result=run(GUARD+PRIOR_CHECK+f'\n"$d/preflight32" direct "$d/avc-{size}p30.skv"\n')
                        fps,copy=verify_preflight(result.stdout,size)
                        results.append(f"{size}p: {fps:.2f} fps, {copy:.3f} ms copy, exact sample hashes and timestamps")
                    run(GUARD+PRIOR_CHECK+checks+f'''
test "$(hash_file "$bin")" = "{hashes['skeuse_videod']}"
test "$(hash_file "$plist")" = "{hashes[PLIST.name]}"
printf '%s\n' '{hashes["H264H2.videodecoder"]}' > "$d/approved.plugin"
printf '%s\n' '{hashes["skeuse_videod"]}' > "$d/approved.daemon"
printf '%s\n' '{hashes[PLIST.name]}' > "$d/approved.plist"
echo 'PERSISTENT PREFLIGHT PASS; existing decoder unchanged.'
''')
                    for result in results:record(result+"\n")
                except Exception:
                    run(GUARD+PRIOR_CHECK+r'''
for f in "$d/run/daemon.log" "$d/run/daemon.err"; do
    if [ -f "$f" ]; then echo "=== $f ==="; tail -n 100 "$f"; fi
done
stop_production
rm -f "$d/approved.plugin" "$d/approved.daemon" "$d/approved.plist"
echo 'Production preflight stopped; previous decoder remains installed.'
''',check=False)
                    raise
            elif a.command=="install":
                run(GUARD+PRIOR_CHECK+INSTALL)
            elif a.command=="rollback":
                run(GUARD+ROLLBACK)
            elif a.command=="status":
                run(GUARD+r'''
for f in "$t" "$d/H264H2.videodecoder" "$d/previous.videodecoder" "$d/original.videodecoder" "$bin"; do
    if [ -s "$f" ]; then sha1sum "$f"; fi
done
ls -l "$plist" "$oldplist" "$d/run/decoder.sock" "$d/approved.plugin" 2>/dev/null || true
ls -ld "$d/run" 2>/dev/null || true
launchctl list | grep -E 'com.skeuse.videod|com.skeuse.videotrial|com.apple.mediaserverd' || true
''')
            else:
                run(GUARD+r'''
for f in "$d/run/plugin.log" "$d/run/daemon.log" "$d/run/daemon.err"; do
    echo "=== $f ==="
    if [ -f "$f" ]; then tail -n 150 "$f"; else echo absent; fi
done
launchctl list | grep -E 'com.skeuse.videod|com.skeuse.videotrial|com.apple.mediaserverd' || true
''')
        finally:
            subprocess.run(["ssh","-p",str(a.port),*opts,"-O","exit",a.target],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
            print("Log:",logpath,flush=True)

if __name__=="__main__":
    try:main()
    except (RuntimeError,subprocess.CalledProcessError,subprocess.TimeoutExpired,OSError) as e:
        print("ERROR:",e,file=sys.stderr);sys.exit(1)
