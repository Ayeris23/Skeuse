# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline tests of the actual persistence scripts, never on a real phone."""
import pathlib
import os
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import persist as p
import recovery as r

class PersistentTest(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory()
        self.addCleanup(self.t.cleanup)
        self.base = pathlib.Path(self.t.name)
        def path(name): return self.base / name
        self.root = path("recovery")
        self.tmp = path("tmp")
        self.job = path("launchd/service.plist")
        self.p = self.root / "persistent-camera-v1"
        self.target = path("H6ISP")
        self.cfg = path("capture.plist")
        self.version = path("version.plist")
        self.ave = path("encoder")
        self.ave_dir = path("ave")
        self.ave_plist = path("launchd/ave.plist")
        self.fw = path("firmware")
        self.flags = self.root / "flags"
        self.flags.mkdir(parents=True)
        self.tmp.mkdir()
        self.ave_dir.mkdir()
        self.job.parent.mkdir()
        self.bin = path("bin")
        self.bin.mkdir()
        for name, body in {"sysctl":"echo N69uAP", "chown":"exit 0", "launchctl":"exit 0"}.items():
            f = self.bin / name
            f.write_text("#!/bin/sh\n" + body + "\n")
            f.chmod(0o755)
        self.env = dict(os.environ, PATH=str(self.bin)+":"+os.environ["PATH"])
        self.old = b"[metadata-continuous-v1.5]"
        self.new = b"[metadata-continuous-v1.6] [camera-recovery-v1]"
        self.write(self.target, self.new)
        self.write(self.root/"installed", b"complete")
        self.write(self.root/"deployed.plugin", self.new)
        self.write(self.version,b"6.1.4 placeholder")
        self.write(self.root/"backup/version", self.version.read_bytes())
        self.write(self.root/"hdr-off.plist", b"off")
        self.write(self.root/"hdr-on.plist", b"on")
        self.write(self.cfg,b"off")
        prior=self.root/"metadata-continuous-v1.5"
        trial=self.root/"metadata-continuous-v1.6"
        for d in (prior,trial): self.write(d/"installed",b"complete")
        self.write(prior/"trial.plugin",self.old)
        self.write(trial/"previous.plugin",self.old)
        self.write(trial/"trial.plugin",self.new)
        self.write(self.ave,b"encoder")
        self.write(self.ave_dir/"trial.videoencoder",self.ave.read_bytes())
        self.write(self.ave_plist,b"ave plist")
        self.write(self.fw,b"test firmware")
        for f in r.BASE_FLAGS+(r.WIDE_FLAG,): self.write(self.flags/f,b"")
        for f in p.REQUIRED+p.OPTIONAL: self.write(self.tmp/f,b"")
        mapping = {r.ROOT:self.root, r.TARGET:self.target,r.CFG:self.cfg,
                   r.VERSION:self.version,r.AVE:self.ave,r.AVE_DIR:self.ave_dir,
                   r.AVE_PLIST:self.ave_plist,p.PLIST:self.job,
                   "/System/Library/MediaCapture/H6ISP/adc-poseidon.bin":self.fw,
                   p.TMP:self.tmp}
        def replace(s):
            for src, dest in sorted(mapping.items(),key=lambda x:-len(x[0])):
                s=s.replace(src,str(dest))
            return s
        for attr,val in {"SETUP":replace(p.SETUP),"CHECK":replace(p.CHECK),
                         "P":str(self.p),"PLIST":str(self.job)}.items():
            q=patch.object(p,attr,val); q.start(); self.addCleanup(q.stop)
    def write(self,path,data):
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
    def runsh(self,script,data=None):
        return subprocess.run(["/bin/sh","-c",script],input=data,
            stdout=subprocess.PIPE,stderr=subprocess.STDOUT,env=self.env)
    def install(self,hdr=False):
        script,data=p.enable_script(hdr)
        result=self.runsh(p.SETUP+script,data)
        self.assertEqual(result.returncode,0,result.stdout.decode())
    def reboot(self):
        for f in self.tmp.iterdir(): f.unlink()
    def boot(self):
        return self.runsh((self.p/"restore-arms.sh").read_text())
    def test_normal_reboot_and_disable(self):
        self.install()
        self.assertTrue(self.job.exists())
        self.reboot()
        ret=self.boot()
        self.assertEqual(ret.returncode,0,ret.stdout.decode())
        self.assertEqual(set(x.name for x in self.tmp.iterdir()),set(p.REQUIRED+p.OPTIONAL))
        self.assertEqual(self.target.read_bytes(),self.new)
        self.assertEqual(self.cfg.read_bytes(),b"off")
        ret=self.runsh(p.SETUP+p.DISABLE)
        self.assertEqual(ret.returncode,0,ret.stdout.decode())
        self.assertFalse(self.job.exists())
        self.assertFalse(self.p.exists())
        self.assertTrue((self.tmp/p.REQUIRED[0]).exists())
    def test_hdr_is_explicit(self):
        self.write(self.cfg,b"on")
        for f in (r.HDR_FLAG,"skeuse_metadata_hdr_required"): self.write(self.flags/f,b"")
        self.write(self.tmp/p.HDR,b"")
        script,data=p.enable_script(False)
        self.assertNotEqual(self.runsh(p.SETUP+script,data).returncode,0)
        self.assertFalse(self.p.exists())
        self.install(True)
        self.reboot()
        ret=self.boot()
        self.assertEqual(ret.returncode,0,ret.stdout.decode())
        self.assertTrue((self.tmp/p.HDR).exists())
    def test_changed_plugin_or_config_refuses(self):
        self.install()
        self.reboot()
        for path in (self.target,self.cfg,self.fw,self.ave,self.ave_plist):
            old=path.read_bytes()
            path.write_bytes(b"changed")
            self.assertNotEqual(self.boot().returncode,0,path)
            self.assertEqual(list(self.tmp.iterdir()),[])
            path.write_bytes(old)
    def test_changed_persistent_setting_refuses(self):
        self.install()
        self.reboot()
        self.write(self.flags/r.TRACE_FLAG,b"")
        self.assertNotEqual(self.boot().returncode,0)
        self.assertEqual(list(self.tmp.iterdir()),[])
    def test_conflict_refuses(self):
        self.install()
        self.reboot()
        self.write(self.tmp/p.CONFLICTS[0],b"")
        self.assertNotEqual(self.boot().returncode,0)
        self.assertEqual([x.name for x in self.tmp.iterdir()],[p.CONFLICTS[0]])
    def test_optional_unpaced_remains_off(self):
        (self.tmp/p.OPTIONAL[0]).unlink()
        self.install()
        self.reboot()
        ret=self.boot()
        self.assertEqual(ret.returncode,0,ret.stdout.decode())
        self.assertEqual(set(x.name for x in self.tmp.iterdir()),set(p.REQUIRED))
    def test_disabled_marker(self):
        self.install()
        self.reboot()
        (self.p/"enabled").unlink()
        self.assertEqual(self.boot().returncode,0)
        self.assertEqual(list(self.tmp.iterdir()),[])
    def test_launchd_failure_leaves_camera_untouched(self):
        ctl=self.bin/"launchctl"
        ctl.write_text('#!/bin/sh\n[ "$1" != load ]\n')
        script,data=p.enable_script(False)
        result=self.runsh(p.SETUP+script,data)
        self.assertNotEqual(result.returncode,0)
        self.assertFalse(self.job.exists())
        self.assertFalse((self.p/"enabled").exists())
        self.assertEqual(self.target.read_bytes(),self.new)
        self.assertEqual(self.cfg.read_bytes(),b"off")
        self.assertEqual(set(x.name for x in self.tmp.iterdir()),set(p.REQUIRED+p.OPTIONAL))
        self.assertEqual(self.runsh(p.SETUP+p.DISABLE).returncode,0)
    def test_symlink_refuses_before_creation(self):
        self.install()
        self.reboot()
        (self.tmp/p.REQUIRED[-1]).symlink_to(self.target)
        self.assertNotEqual(self.boot().returncode,0)
        self.assertEqual(len(list(self.tmp.iterdir())),1)
        self.assertEqual(self.target.read_bytes(),self.new)

if __name__=="__main__": unittest.main()
