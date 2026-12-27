#!/usr/bin/env python3
"""Reversible hardware encoder trial. Does not modify the H6ISP or photo flags."""
import argparse, pathlib, plistlib, subprocess, sys
HERE=pathlib.Path(__file__).resolve().parent
ROOT="/Library/SkeuSEAVETrial-v1"
TARGET="/System/Library/VideoEncoders/H264H2.videoencoder"
PLIST="/Library/LaunchDaemons/com.skeuse.avetrial.plist"
GUARD=f"""
set -e
model="$(sysctl -n hw.model | tr '[:upper:]' '[:lower:]')"
case "$model" in n69ap|n69uap) ;; *) echo "Unexpected hardware: $model"; exit 2;; esac
test -x /usr/lib/dyld64
test -s /System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64
d='{ROOT}'
target='{TARGET}'
plist='{PLIST}'
"""
RESTART="""
killall Camera 2>/dev/null || true
killall mediaserverd 2>/dev/null || true
launchctl start com.apple.mediaserverd 2>/dev/null || true
"""
UNLOAD="""
launchctl unload "$plist" 2>/dev/null || true
rm -f "$plist" "$d/run/encoder.sock"
"""
def binary(name, magic):
    p=HERE/"out"/name
    if not p.is_file():sys.exit("Run ./build.sh on your Mac first.")
    data=p.read_bytes()
    if len(data)<1000 or data[:4]!=magic:sys.exit(f"Unexpected Mach-O: {p}")
    return data

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("command",choices=["install","status","logs","restore"])
    ap.add_argument("--host",default="127.0.0.1")
    ap.add_argument("--port",default=2222,type=int)
    args=ap.parse_args()
    ssh=["ssh","-o","HostKeyAlgorithms=+ssh-rsa","-o","PubkeyAcceptedAlgorithms=+ssh-rsa","-p",str(args.port),"root@"+args.host]
    def run(script,payload=None):subprocess.run(ssh+[script],input=payload,check=True)
    if args.command=="install":
        da=binary("ave_bridge",b"\xcf\xfa\xed\xfe")
        pre=binary("preflight",b"\xce\xfa\xed\xfe")
        plug=binary("H264H2.videoencoder",b"\xce\xfa\xed\xfe")
        plist=plistlib.dumps({"Label":"com.skeuse.avetrial","ProgramArguments":[ROOT+"/ave_bridge"],
            "UserName":"mobile","RunAtLoad":True,"KeepAlive":True,"ThrottleInterval":3,
            "StandardOutPath":ROOT+"/run/daemon.log","StandardErrorPath":ROOT+"/run/daemon.err"},fmt=plistlib.FMT_XML)
        run(GUARD+f"""
test -s "$target"
if [ -e "$d" ] || [ -e "$plist" ]; then
    echo "A previous trial directory or plist already exists. Run video.py restore first if installed." >&2
    exit 3
fi
mkdir -m 755 "$d"
mkdir -m 700 "$d/run"
chown root:wheel "$d"
chown mobile:mobile "$d/run"
cp -p "$target" "$d/original.videoencoder"
test -s "$d/original.videoencoder"
replaced=0
cleanup() {{
    code=$?
    trap - EXIT
    if [ "$code" != 0 ]; then
        echo "Trial installation failed; preserving/restoring previous encoder."
        if [ "$replaced" = 1 ]; then
            if cp -p "$d/original.videoencoder" "$target.avetrial.restore" && mv -f "$target.avetrial.restore" "$target"; then
                {RESTART}
            else
                echo "Automatic restore failed. Run video.py restore immediately." >&2
                exit 4
            fi
        fi
        {UNLOAD}
        echo "Diagnostic files retained at $d; video.py logs / restore available."
    fi
    exit "$code"
}}
trap cleanup EXIT
dd bs=1 count={len(da)} of="$d/ave_bridge" 2>/dev/null
dd bs=1 count={len(pre)} of="$d/preflight" 2>/dev/null
dd bs=1 count={len(plug)} of="$d/trial.videoencoder" 2>/dev/null
cat > "$d/trial.plist"
test "$(wc -c < "$d/ave_bridge" | tr -d ' ')" = '{len(da)}'
test "$(wc -c < "$d/preflight" | tr -d ' ')" = '{len(pre)}'
test "$(wc -c < "$d/trial.videoencoder" | tr -d ' ')" = '{len(plug)}'
test "$(wc -c < "$d/trial.plist" | tr -d ' ')" = '{len(plist)}'
chown root:wheel "$d/ave_bridge" "$d/preflight" "$d/trial.videoencoder" "$d/trial.plist"
chmod 755 "$d/ave_bridge" "$d/preflight" "$d/trial.videoencoder"
chmod 644 "$d/trial.plist"
mkdir -p /Library/LaunchDaemons
cp -p "$d/trial.plist" "$plist"
launchctl load "$plist"
i=0
while [ ! -S "$d/run/encoder.sock" ] && [ "$i" -lt 12 ]; do sleep 1; i=$((i+1)); done
test -S "$d/run/encoder.sock"
echo 'Running 1080p bridge preflight before touching the installed plugin...'
su mobile -c "$d/preflight"
cp -p "$d/trial.videoencoder" "$target.avetrial.new"
replaced=1
mv -f "$target.avetrial.new" "$target"
touch "$d/installed"
{RESTART}
echo 'Hardware trial installed. Existing camera / photo flags unchanged.'
""",da+pre+plug+plist)
    elif args.command=="restore":
        run(GUARD+f"""
test -s "$d/original.videoencoder"
cp -p "$d/original.videoencoder" "$target.avetrial.restore"
mv -f "$target.avetrial.restore" "$target"
{RESTART}
{UNLOAD}
echo 'Original encoder restored. H6ISP and photo settings untouched.'
# Preserve logs, backup and binaries in a uniquely named recording of this trial.
archive="$d.restored.$(date +%s)"
test ! -e "$archive"
mv "$d" "$archive"
echo "Archived at $archive"
""")
    elif args.command=="status":
        run(GUARD+"""
sysctl hw.model hw.machine
ls -l "$target" "$d/original.videoencoder" "$d/installed" "$d/run/encoder.sock" 2>/dev/null || true
launchctl list | grep -E 'com.skeuse.avetrial|com.apple.mediaserverd' || true
for p in /private/var/tmp/skeuse_camera_yuvvideo /private/var/tmp/skeuse_camera_nativecfg /private/var/tmp/skeuse_camera_photo_rate_native; do
    if [ -e "$p" ]; then echo "$p on"; else echo "$p off"; fi
done
""")
    else:
        run(GUARD+"""
for f in "$d/run/daemon.log" "$d/run/daemon.err" "$d/run/plugin.log"; do
    echo "=== $f ==="
    if [ -f "$f" ]; then tail -n 100 "$f"; else echo absent; fi
done
echo '=== newest movies ==='
ls -lt /var/mobile/Media/DCIM/*/*.MOV 2>/dev/null | head -n 5 || true
""")
if __name__=="__main__":
    try:main()
    except subprocess.CalledProcessError as e:sys.exit(e.returncode)
