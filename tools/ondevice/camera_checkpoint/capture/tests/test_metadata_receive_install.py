# SPDX-License-Identifier: GPL-2.0-or-later
import pathlib,sys,tempfile,subprocess,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
import receive as u
import readback as rb
import recovery as r

class MetadataContinuousInstall(unittest.TestCase):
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
            old=b"\xce\xfa\xed\xfe [camera-recovery-v1] [ae-compare-v1] [ae-readback-v1] [metadata-pool-v1] [metadata-continuous-v1.5]"
            new=old+b" [metadata-continuous-v1.6]"
            prior=root/"metadata-continuous-v1.5"
            trial=root/"metadata-continuous-v1.6"
            log=root/"logs/skeuse_h6isp.log"
            paths={target:old,cfg:b"off",version:b"OS",
                   root/"installed":b"complete",root/"deployed.plugin":old,
                   root/"hdr-off.plist":b"off",root/"hdr-on.plist":b"on",
                   root/"backup/version":b"OS",prior/"installed":b"complete",
                   prior/"trial.plugin":old,log:b"[ae-readback-v1] bias-ok stale\n",
                   d/"System/Library/MediaCapture/H6ISP/adc-poseidon.bin":b"\0"*rb.SIZE}
            for p,v in paths.items():
                p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(v)
            keep=["skeuse_ae_compare_v1","skeuse_ae_native_v1","skeuse_camera_fast_switch_v4","skeuse_camera_unpaced_switch_v1"]
            for n in keep:(vars/n).touch()
            bias=vars/"skeuse_ae_readback_bias_v1"
            params=vars/"skeuse_ae_readback_params_v1"
            pool=vars/"skeuse_metadata_pool_v1"
            def run(s,payload=None,success=True,inject=False,expected_cfg=b"off"):
                body=(u.GUARD+s).replace("/System/Library",str(d/"System/Library")).replace("/Library/SkeuSE",str(d/"Library/SkeuSE")).replace("/Library/LaunchDaemons",str(d/"Library/LaunchDaemons")).replace("/private/var/tmp",str(vars))
                pre="sysctl() { echo n69uap; }; chown() { :; }; killall() { :; }; launchctl() { :; };\n"
                if inject:
                    pre+=f'mv() {{ if [ "$1" = "{root}/deployed.metacontinuous16.new" ]; then return 1; else command mv "$@"; fi; }};\n'
                q=subprocess.run(["/bin/sh","-c",pre+body],input=payload,capture_output=True)
                self.assertEqual(q.returncode==0,success,repr(q.stdout+q.stderr))
                self.assertTrue(all((vars/n).exists() for n in keep))
                self.assertEqual(cfg.read_bytes(),expected_cfg)
                self.assertEqual((prior/"trial.plugin").read_bytes(),old)
            script,payload=u.install_script(old,new)
            run(script,payload)
            self.assertEqual(target.read_bytes(),new)
            self.assertEqual((root/"deployed.plugin").read_bytes(),new)
            self.assertFalse(bias.exists() or params.exists())
            self.assertFalse(pool.exists())
            ring=vars/"skeuse_metadata_ring_v1"
            assert not ring.exists()
            params.touch()
            run(u.RING,success=False)
            params.unlink()
            pool.touch()
            run(u.RING,success=False)
            pool.unlink()
            old_arm=vars/"skeuse_metadata_rolling_v1"
            old_arm.touch()
            run(u.RING,success=False)
            old_arm.unlink()
            run(u.RING)
            self.assertTrue(ring.exists())
            run(u.RING)
            self.assertTrue(ring.exists())
            warm=vars/"skeuse_metadata_warm_v1"
            self.assertFalse(warm.exists())
            run(u.WARM)
            self.assertTrue(ring.exists() and warm.exists())
            drain=vars/"skeuse_camera_drain_switch_v4"
            drain.touch()
            run(u.WARM,success=False)
            drain.unlink()
            run(u.RING)
            self.assertTrue(ring.exists() and not warm.exists())
            run(u.WARM)
            hdrmeta=vars/"skeuse_metadata_hdr_v1"
            run(u.HDR,expected_cfg=b"on")
            required=f/"skeuse_metadata_hdr_required"
            self.assertTrue(ring.exists() and warm.exists() and hdrmeta.exists() and (f/r.HDR_FLAG).exists() and required.exists())
            run(u.RESTORE,success=False,expected_cfg=b"on")
            run(u.RING,success=False,expected_cfg=b"on")
            run(r.mode_script("hdr-off"))
            self.assertTrue(ring.exists() and warm.exists() and not hdrmeta.exists() and not (f/r.HDR_FLAG).exists() and not required.exists())
            run(u.OFF)
            self.assertFalse(ring.exists() or warm.exists())
            run(u.WARM)
            run(u.RESTORE)
            self.assertFalse(ring.exists() or warm.exists())
            self.assertEqual(target.read_bytes(),old)
            self.assertEqual((root/"deployed.plugin").read_bytes(),old)
            self.assertFalse(trial.exists())
            # Installation fails transactionally if replacement of the
            # deployed recovery copy is interrupted.
            run(script,payload,success=False,inject=True)
            self.assertEqual(target.read_bytes(),old)
            self.assertEqual((root/"deployed.plugin").read_bytes(),old)
if __name__=="__main__":
    unittest.main()
