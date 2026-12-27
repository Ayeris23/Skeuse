# SPDX-License-Identifier: GPL-2.0-or-later
import pathlib,sys,tempfile,subprocess,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
import readback as u
import recovery as r

class ReadbackInstall(unittest.TestCase):
    def test_stage_and_rollback(self):
        with tempfile.TemporaryDirectory() as rootdir:
            d=pathlib.Path(rootdir)
            root=d/r.ROOT.lstrip("/")
            target=d/r.TARGET.lstrip("/")
            cfg=d/r.CFG.lstrip("/")
            version=d/r.VERSION.lstrip("/")
            vars=d/"private/var/tmp"
            vars.mkdir(parents=True)
            f=root/"flags";f.mkdir(parents=True)
            for n in r.BASE_FLAGS:(f/n).touch()
            old=b"\xce\xfa\xed\xfe [camera-recovery-v1] [ae-compare-v1]"
            new=old+b" [ae-readback-v1]"
            prior=root/"ae-compare-v1"
            trial=root/"ae-readback-v1"
            log=root/"logs/skeuse_h6isp.log"
            paths={target:old,cfg:b"off",version:b"OS",
                   root/"installed":b"complete",root/"deployed.plugin":old,
                   root/"hdr-off.plist":b"off",root/"hdr-on.plist":b"on",
                   root/"backup/version":b"OS",prior/"installed":b"complete",
                   prior/"trial.plugin":old,log:b"[ae-readback-v1] bias-ok stale\n",
                   d/"System/Library/MediaCapture/H6ISP/adc-poseidon.bin":b"\0"*u.SIZE}
            for p,v in paths.items():
                p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(v)
            keep=["skeuse_ae_compare_v1","skeuse_ae_native_v1","skeuse_camera_fast_switch_v4","skeuse_camera_unpaced_switch_v1"]
            for n in keep:(vars/n).touch()
            bias=vars/"skeuse_ae_readback_bias_v1"
            params=vars/"skeuse_ae_readback_params_v1"
            def run(s,payload=None,success=True,inject=False):
                body=(u.GUARD+s).replace("/System/Library",str(d/"System/Library")).replace("/Library/SkeuSE",str(d/"Library/SkeuSE")).replace("/Library/LaunchDaemons",str(d/"Library/LaunchDaemons")).replace("/private/var/tmp",str(vars))
                pre="sysctl() { echo n69uap; }; chown() { :; }; killall() { :; }; launchctl() { :; };\n"
                if inject:
                    pre+=f'mv() {{ if [ "$1" = "{root}/deployed.aereadback.new" ]; then return 1; else command mv "$@"; fi; }};\n'
                q=subprocess.run(["/bin/sh","-c",pre+body],input=payload,capture_output=True)
                self.assertEqual(q.returncode==0,success,repr(q.stdout+q.stderr))
                self.assertTrue(all((vars/n).exists() for n in keep))
                self.assertEqual(cfg.read_bytes(),b"off")
                self.assertEqual((prior/"trial.plugin").read_bytes(),old)
            script,payload=u.install_script(old,new)
            run(script,payload)
            self.assertEqual(target.read_bytes(),new)
            self.assertEqual((root/"deployed.plugin").read_bytes(),new)
            self.assertFalse(bias.exists() or params.exists())
            run(u.PARAMS,success=False)
            run(u.BIAS)
            self.assertTrue(bias.exists())
            run(u.PARAMS,success=False) # stale success BEFORE arming must not count
            with log.open("ab") as fp:fp.write(b"[ae-readback-v1] bias-ok session=1 frame=30 returned=158\n")
            run(u.PARAMS)
            self.assertTrue(params.exists());self.assertFalse(bias.exists())
            run(u.OFF)
            self.assertFalse(bias.exists() or params.exists())
            run(u.RESTORE)
            self.assertEqual(target.read_bytes(),old)
            self.assertEqual((root/"deployed.plugin").read_bytes(),old)
            self.assertFalse(trial.exists())
            run(script,payload,success=False,inject=True)
            self.assertEqual(target.read_bytes(),old)
            self.assertEqual((root/"deployed.plugin").read_bytes(),old)
            self.assertFalse((trial/"installed").exists())

if __name__=="__main__":unittest.main()
