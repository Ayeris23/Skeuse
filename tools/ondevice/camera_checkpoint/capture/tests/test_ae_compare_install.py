"""Mock actual installer/rollback, including reboot and unchanged teardown."""
import hashlib
import pathlib
import subprocess
import sys
import tempfile
import unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
import recovery as r
import exposure as u

class TestAECompare(unittest.TestCase):
    def test_inherited_code_unchanged(self):
        s=(pathlib.Path(__file__).resolve().parents[1]/"src/h6isp_mediacapture.c").read_text()
        for a,b,digest in (
            ("typedef struct H6Stream {","} H6Stream;","93dabbe123931605ee59286e3fd63ac654afd3f6d5a86db65c4dbf0db2a55bf0"),
            ("static void on_frame_done(void *refcon, kern_return_t result, void **args, uint32_t numArgs) {","/* Stream Start / Stop","f3442b06ba2b3caff04a957367d7c8419b07cf4d2d180655e255a5486c3fe204"),
            ("static OSStatus h6_stream_stop(FigCaptureStreamRef streamRef) {","/* Stream Properties & Lifecycle","e23d5550cf0c196469b22d6901530eb465ef87ed88327eacdecbcb181ad36bdd"),
            ("static unsigned switch_pending_locked(H6Stream *st) {","static void recycle_free_slots_locked(H6Stream *st) {","e6729cae7d788af0e393a61e20ec322a97bfbf6cd06a6db68e78a826901e560d"),
        ):
            x=s[s.index(a):s.index(b,s.index(a))]
            if a.startswith("static void on_frame_done"):
                x=x.replace('    if(video_valid && st->trial_yuv_photo && st->frame_count%30==0)\n        ae_readback_tick(st);\n','',1)
                x=x.replace('    if(video_valid && st->trial_yuv_photo &&\n       (st->frame_count==1 || st->frame_count==15 || st->frame_count==30 || st->frame_count%60==0))\n        ae_compare_sample(st,slot,"preview");\n','',1)
                x=x.replace('                if(!qerr && st->trial_yuv_photo)ae_compare_sample(st,slot,"still");\n','',1)
            self.assertEqual(hashlib.sha256(x.encode()).hexdigest(),digest)
        self.assertNotIn("NcadTrace",s)
        self.assertNotIn("[native-cadence-v1]",s)
    def test_lifecycle(self):
        with tempfile.TemporaryDirectory(prefix="skeuse-unpaced-") as tmp:
            d=pathlib.Path(tmp)
            root=d/r.ROOT.lstrip("/")
            target=d/r.TARGET.lstrip("/")
            cfg=d/r.CFG.lstrip("/")
            version=d/r.VERSION.lstrip("/")
            ave=d/r.AVE.lstrip("/")
            flags=root/"flags"
            trial=root/"ae-compare-v1"
            tmpdir=d/"private/var/tmp";tmpdir.mkdir(parents=True)
            arm=tmpdir/"skeuse_ae_compare_v1"
            native=tmpdir/"skeuse_ae_native_v1"
            video_unpaced=tmpdir/"skeuse_camera_unpaced_switch_v1"
            video_unpaced.touch()
            v4_fast=tmpdir/"skeuse_camera_fast_switch_v4"
            v4_drain=tmpdir/"skeuse_camera_drain_switch_v4"
            v4_fast.touch()
            old=b"\xce\xfa\xed\xfe "+b" ".join(r.MARKERS+(r.NEW_MARKER,b"[mode-switch-v1]",b"[mode-switch-warm-v2]",b"[mode-switch-drain-v4]",b"[unpaced-switch-v1]"))
            new=old+b" "+u.MARKER
            base={target:old,cfg:b"h off",version:b"OS",ave:b"ave plugin",
                  root/"installed":b"complete\n",root/"deployed.plugin":old,root/"hdr-off.plist":b"h off",root/"hdr-on.plist":b"h on",
                  root/"backup/version":b"OS",root/"backup/plugin":b"pre-recovery snapshot",
                  root/"unpaced-switch-v1/installed":b"complete",root/"unpaced-switch-v1/trial.plugin":old}
            for p,v in base.items():p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(v)
            flags.mkdir()
            for f in r.BASE_FLAGS+(r.WIDE_FLAG,):(flags/f).touch()
            expected_flags=set(p.name for p in flags.iterdir())
            def unchanged():
                self.assertEqual({p.name for p in flags.iterdir()},expected_flags)
                self.assertEqual(cfg.read_bytes(),b"h off")
                self.assertEqual(ave.read_bytes(),b"ave plugin")
                self.assertEqual((root/"backup/plugin").read_bytes(),b"pre-recovery snapshot")
                self.assertEqual((root/"unpaced-switch-v1/trial.plugin").read_bytes(),old)
            def run(s,payload=None,fail=False,inject=False):
                body=(u.GUARD+s).replace("/System/Library",str(d/"System/Library")).replace("/Library/SkeuSE",str(d/"Library/SkeuSE")).replace("/Library/LaunchDaemons",str(d/"Library/LaunchDaemons")).replace("/private/var/tmp",str(tmpdir))
                pre='sysctl() { echo n69uap; }; chown() { :; }; killall() { :; }; launchctl() { :; };\n'
                if inject:pre+=f'mv() {{ if [ "$1" = "{root}/deployed.aecompare.new" ]; then return 1; else command mv "$@"; fi; }};\n'
                subprocess.run(["/bin/sh","-n"],input=(pre+body).encode(),check=True)
                q=subprocess.run(["/bin/sh","-c",pre+body],input=payload)
                self.assertEqual(q.returncode!=0,fail)
            script,payload=u.install_script(old,new)
            run(u.NATIVE,fail=True)
            # Refuse if HDR is still enabled; no plugin changes.
            cfg.write_bytes(b"h on");(flags/r.HDR_FLAG).touch()
            run(script,payload,fail=True);self.assertFalse(trial.exists())
            cfg.write_bytes(b"h off");(flags/r.HDR_FLAG).unlink()
            run(script,payload)
            self.assertEqual(target.read_bytes(),new)
            self.assertEqual((root/"deployed.plugin").read_bytes(),new)
            self.assertEqual((trial/"previous.plugin").read_bytes(),old)
            self.assertFalse(arm.exists());self.assertFalse(native.exists());unchanged()
            self.assertTrue(v4_fast.exists());self.assertTrue(video_unpaced.exists())
            run(script,payload,fail=True)
            run(u.BASELINE);self.assertTrue(arm.exists());self.assertFalse(native.exists())
            run(u.NATIVE);self.assertTrue(arm.exists());self.assertTrue(native.exists())
            unchanged();self.assertTrue(v4_fast.exists());self.assertTrue(video_unpaced.exists())
            run(u.BASELINE);self.assertTrue(arm.exists());self.assertFalse(native.exists())
            # A reboot clears volatile exposure flags, but no persistent flags or config.
            arm.unlink();v4_fast.unlink();video_unpaced.unlink()
            run(u.OFF);self.assertFalse(arm.exists());self.assertFalse(native.exists());unchanged()
            # Native testing remains valid without video experiments; both are independent.
            run(u.NATIVE);self.assertTrue(native.exists())
            (flags/r.HDR_FLAG).touch();run(u.NATIVE,fail=True)
            (flags/r.HDR_FLAG).unlink()
            cfg.write_bytes(b"h on");run(u.NATIVE,fail=True);cfg.write_bytes(b"h off")
            run(u.OFF);self.assertFalse(arm.exists());self.assertFalse(native.exists())
            v4_fast.touch();video_unpaced.touch()
            run(u.NATIVE);run(u.RESTORE)
            self.assertFalse(arm.exists());self.assertFalse(native.exists());self.assertFalse(trial.exists())
            self.assertTrue(v4_fast.exists());self.assertTrue(video_unpaced.exists())
            self.assertEqual(target.read_bytes(),old)
            self.assertEqual((root/"deployed.plugin").read_bytes(),old);unchanged()
            # Force failure between replacements; preserve exact prior bytes.
            run(script,payload,fail=True,inject=True)
            self.assertEqual(target.read_bytes(),old)
            self.assertEqual((root/"deployed.plugin").read_bytes(),old)
            self.assertEqual((trial/"previous.plugin").read_bytes(),old)
            self.assertFalse((trial/"installed").exists());unchanged()
if __name__=="__main__":unittest.main()
