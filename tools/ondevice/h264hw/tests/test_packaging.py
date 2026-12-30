#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Host-side packaging tests. Uses throwaway files and mock launchctl, not a phone."""
from pathlib import Path
import hashlib
import importlib.util
import io
import os
import plistlib
import shutil
import stat
import subprocess
import tarfile
import tempfile
import unittest

REPO=Path(__file__).resolve().parents[4]
def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    mod=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod
controller=load("h264deploy",REPO/"tools/deploy_h264hw.py")
flash=load("flash_image",REPO/"tools/build_flash_image.py")
def write(path,data=b"test"):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_bytes(data)
    return path

class Packaging(unittest.TestCase):
    def test_offline_stage_and_tar_ownership(self):
        with tempfile.TemporaryDirectory() as td:
            tmp=Path(td);repo=tmp/"repo";root=tmp/"rootfs"
            script=repo/"tools/stage_h264hw_decoder.sh"
            write(script,(REPO/"tools/stage_h264hw_decoder.sh").read_bytes())
            job="deploy/h264hw/com.skeuse.videod.plist"
            write(repo/job,(REPO/job).read_bytes())
            out=repo/"tools/ondevice/out/h264hw"
            write(out/"skeuse_videod",b"daemon")
            write(out/"H264H2.videodecoder",b"new")
            write(root/"usr/lib/dyld64").chmod(0o755)
            write(root/"System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64")
            write(root/"System/Library/CoreServices/SystemVersion.plist",
                  plistlib.dumps({"ProductVersion":"6.1.4","ProductBuildVersion":"10B350"}))
            target=write(root/"System/Library/VideoDecoders/H264H2.videodecoder",b"old")
            def stage():
                return subprocess.run(["bash",str(script),str(root)],capture_output=True,check=True)
            stage()
            d=root/"Library/SkeuSEVideo"
            self.assertEqual(target.read_bytes(),b"new")
            self.assertEqual((d/"original.videodecoder").read_bytes(),b"old")
            self.assertEqual(stat.S_IMODE((d/"run").stat().st_mode),0o700)
            stage()
            self.assertEqual((d/"original.videodecoder").read_bytes(),b"old")
            # A revised build can replace the old hardware build while preserving backup.
            write(out/"H264H2.videodecoder",b"newer")
            stage()
            self.assertEqual(target.read_bytes(),b"newer")
            self.assertEqual((d/"original.videodecoder").read_bytes(),b"old")
            # Unknown modifications have to be reviewed; never overwrite them.
            target.write_bytes(b"unknown")
            with self.assertRaises(subprocess.CalledProcessError):stage()
            self.assertEqual(target.read_bytes(),b"unknown")
            owners=flash.Owners("",table={"":[0,0,0o755,stat.S_IFDIR]})
            buf=io.BytesIO()
            with tarfile.open(fileobj=buf,mode="w") as tf:flash.add_tree(tf,str(root),"","",owners)
            buf.seek(0)
            with tarfile.open(fileobj=buf) as tf:
                member=tf.getmember("./Library/SkeuSEVideo/run")
                self.assertEqual((member.uid,member.gid,member.mode),(501,501,0o700))
                plist=tf.getmember("./System/Library/LaunchDaemons/com.skeuse.videod.plist")
                self.assertEqual((plist.uid,plist.gid,plist.mode),(0,0,0o644))
    def test_verifier(self):
        for size,(_,samples) in controller.FIXTURES.items():
            dims={"720":"1280x720","1080":"1920x1080"}[size]
            txt="\n".join(f"sample={k} y={v[0]} uv={v[1]} MATCH" for k,v in samples.items())
            txt+=f"\nresult mode=direct dims={dims} copied=240/240 samples=4/4 elapsed=2.400 fps=100.00 copy_ms=1.200\nPREFLIGHT PASS\n"
            self.assertEqual(controller.verify_preflight(txt,size),(100.0,1.2))
            for altered in (txt.replace("fps=100.00","fps=29.99"),
                            txt+"IOSurfaceClientCopyValue warning\n",
                            txt.replace("MATCH","WRONG",1),
                            txt.replace(next(iter(samples.values()))[0],"00000000")):
                with self.assertRaises(RuntimeError):controller.verify_preflight(altered,size)
    def test_live_migration_mock(self):
        with tempfile.TemporaryDirectory() as td:
            tmp=Path(td)
            d=tmp/"video";old=tmp/"trial";target=write(tmp/"decoder",b"working-v1.1")
            bin=tmp/"videod";plist=tmp/"system/com.skeuse.videod.plist"
            oldplist=write(tmp/"library/com.skeuse.videotrial.plist",b"old-job")
            plist.parent.mkdir()
            write(old/"original.videodecoder",b"software")
            write(old/"refine-v1.1/H264H2-refined.videodecoder",b"working-v1.1")
            write(old/"daemon64",b"old-daemon")
            (old/"run").mkdir()
            # Represent socket readiness with a regular file in host mocks.
            write(old/"run/decoder.sock")
            # Bypass only real-device guards/ownership and process manipulation.
            mock=tmp/"mock";mock.mkdir()
            write(mock/"chown",b"#!/bin/sh\nexit 0\n").chmod(0o755)
            write(mock/"killall",b"#!/bin/sh\nexit 0\n").chmod(0o755)
            write(mock/"launchctl",b"""#!/usr/bin/env python3
import sys,os
from pathlib import Path
root=Path(os.environ["MOCK_ROOT"])
state=root/"state"
labels=set(state.read_text().splitlines())
cmd=sys.argv[1]
if cmd=="list":
    for label in sorted(labels):print("55 - "+label)
elif cmd in ("load","unload"):
    label=Path(sys.argv[2]).stem
    sock=root/("video" if label=="com.skeuse.videod" else "trial")/"run/decoder.sock"
    if cmd=="load":
        labels.add(label)
        sock.touch()
    else:
        labels.discard(label)
        sock.unlink(missing_ok=True)
    state.write_text("\n".join(sorted(labels)))
""").chmod(0o755)
            # Python script must contain literal escape sequences.
            m=mock/"launchctl";m.write_text(m.read_text().replace('state.write_text("\n".join', 'state.write_text("\\n".join'))
            write(tmp/"state",b"com.skeuse.videotrial")
            # Use only the shared shell helpers from the production guard.
            funcs=controller.GUARD[controller.GUARD.index("hash_file()"):]
            import shlex
            env={**os.environ,"PATH":str(mock)+os.pathsep+os.environ["PATH"],"MOCK_ROOT":str(tmp)}
            setup="set -e\n"+"\n".join(f"{k}={shlex.quote(str(v))}" for k,v in
                  dict(d=d,t=target,bin=bin,plist=plist,old=old,oldplist=oldplist).items())+"\n"+funcs
            def run(s):
                p=subprocess.run(["sh","-c",(setup+s).replace("-S ", "-f ")],env=env,capture_output=True,text=True)
                self.assertEqual(p.returncode,0,p.stdout+p.stderr)
            run(controller.STAGE+controller.PRIOR_CHECK)
            self.assertEqual((d/"previous.videodecoder").read_bytes(),b"working-v1.1")
            self.assertEqual((d/"original.videodecoder").read_bytes(),b"software")
            self.assertEqual(target.read_bytes(),b"working-v1.1")
            for f,content in (("skeuse_videod",b"new-daemon"),("com.skeuse.videod.plist",b"new-job"),
                              ("H264H2.videodecoder",b"persistent"),("preflight32",b"test"),
                              ("avc-720p30.skv",b"test"),("avc-1080p30.skv",b"test")):
                write(d/f,content)
            run(controller.START)
            for marker,f in (("approved.plugin","H264H2.videodecoder"),("approved.daemon","skeuse_videod"),("approved.plist","com.skeuse.videod.plist")):
                write(d/marker,(hashlib.sha1((d/f).read_bytes()).hexdigest()+"\n").encode())
            run(controller.PRIOR_CHECK+controller.INSTALL)
            self.assertEqual(target.read_bytes(),b"persistent")
            self.assertFalse(oldplist.exists())
            self.assertEqual((tmp/"state").read_text(),"com.skeuse.videod")
            run(controller.ROLLBACK)
            self.assertEqual(target.read_bytes(),b"working-v1.1")
            self.assertTrue(oldplist.exists())
            self.assertFalse(plist.exists())
            self.assertEqual((tmp/"state").read_text(),"com.skeuse.videotrial")
            self.assertEqual((d/"original.videodecoder").read_bytes(),b"software")

if __name__=="__main__":
    unittest.main()
