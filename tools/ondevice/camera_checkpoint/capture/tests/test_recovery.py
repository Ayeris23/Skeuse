"""Host tests for the actual recovery shell, with synthetic files only."""
import pathlib
import plistlib
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
import recovery as r

def fixture(hdr=True):
    size={"Width":4032,"Height":3024,"PixelFormatType":"420f"}
    return {"AVCaptureDevices":[
        {"position":1,"mediaType":"vide","hdrSupported":hdr,"formats":[size.copy(),{"Width":1920,"Height":1080}],
         "AVCaptureSessionPresetPhoto":{"LiveSourceOptions":{"Capture":size.copy(),"Sensor":size.copy(),"Preview":size.copy(),"HDR":hdr,"HDRSavePreBracketedFrameAsEV0":True}},
         "AVCaptureSessionPresetHigh":{"W":1920,"H":1080},"other":{"HDR":42}},
        {"position":2,"mediaType":"vide","hdrSupported":False,"formats":[{"Width":1280,"Height":960}]}]}

def fake_plugin(extra):
    return b"\xce\xfa\xed\xfe "+b" ".join(r.MARKERS)+extra

class TestRecovery(unittest.TestCase):
    def test_variants(self):
        for hdr in (True,False):
            data=plistlib.dumps(fixture(hdr),fmt=plistlib.FMT_BINARY)
            off,on=r.checked_config(data)
            self.assertEqual((on if hdr else off),data)
            self.assertEqual(plistlib.loads(off),fixture(False))
            self.assertEqual(plistlib.loads(on),fixture(True))
        x=fixture();x["AVCaptureDevices"][0]["AVCaptureSessionPresetPhoto"]["LiveSourceOptions"]["Sensor"]["Width"]=3264
        with self.assertRaises(ValueError):r.checked_config(plistlib.dumps(x))
        x=fixture();x["AVCaptureDevices"][0]["formats"][0]["Height"]=2448
        with self.assertRaises(ValueError):r.checked_config(plistlib.dumps(x))
    def test_snapshot(self):
        self.assertEqual(r.parse_snapshot(b"SKEUSE_CAMERA_SNAPSHOT_1\n2\n1\n3\nabcdef"),(b"ab",b"c",b"def"))
        for bad in (b"abc",b"SKEUSE_CAMERA_SNAPSHOT_1\n2\n1\n4\nabcdef",b"SKEUSE_CAMERA_SNAPSHOT_1\n-1\n1\n3\nabc"):
            with self.assertRaises(ValueError):r.parse_snapshot(bad)
    def test_source_paths(self):
        src=pathlib.Path(__file__).resolve().parents[1]/"src"
        text="\n".join(p.read_text() for p in src.iterdir() if p.suffix in (".c",".h"))
        for flag in r.ALL_FLAGS:
            self.assertIn(r.ROOT+"/flags/"+flag,text)
            self.assertNotIn('/private/var/tmp/'+flag+'"',text)
        self.assertIn(r.ROOT+"/logs/skeuse_h6isp.log",text)
        self.assertNotIn("[native-cadence-v1]",text)
        self.assertNotIn("NcadTrace",text)
    def test_deployment(self):
        with tempfile.TemporaryDirectory(prefix="skeuse-recovery-") as tmp:
            d=pathlib.Path(tmp)
            T=d/"System/Library/MediaCapture/H6ISP.mediacapture"
            C=d/"System/Library/Frameworks/MediaToolbox.framework/N69/AVCaptureSession.plist"
            V=d/"System/Library/CoreServices/SystemVersion.plist"
            A=d/"System/Library/VideoEncoders/H264H2.videoencoder"
            AV=d/"Library/SkeuSEAVETrial-v1"
            AP=d/"Library/LaunchDaemons/com.skeuse.avetrial.plist"
            R=d/"Library/SkeuSECameraRecovery-v1"
            old=fake_plugin(b" [native-cadence-v1]")
            new=fake_plugin(b" [camera-recovery-v1]")
            cfg=plistlib.dumps(fixture(),fmt=plistlib.FMT_BINARY)
            version=plistlib.dumps({"ProductVersion":"6.1.4","ProductBuildVersion":"10B350"})
            encoder=b"encoder [avetrial]"
            for p,data in [(T,old),(C,cfg),(V,version),(A,encoder),(AP,b"ave launch plist")]:
                p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
            AV.mkdir()
            vartmp=d/"private/var/tmp";vartmp.mkdir(parents=True)
            restart=d/"restart.log"
            # Use the exact shell payload; stub only system operations unavailable
            # on this host and remap device paths to a disposable directory.
            def run(script,payload=None,capture=False,fail=False,fail_cfg_mv=False):
                body=(r.GUARD+script).replace("/System/Library",str(d/"System/Library")).replace("/Library/SkeuSE",str(d/"Library/SkeuSE")).replace("/Library/LaunchDaemons",str(d/"Library/LaunchDaemons")).replace("/private/var/tmp",str(vartmp))
                # Mapping all /Library/SkeuSE references does not touch System/Library paths.
                prefix=f'sysctl() {{ echo n69uap; }}; chown() {{ :; }}; killall() {{ echo "$*" >> "{restart}"; }}; launchctl() {{ :; }};\n'
                if fail_cfg_mv:
                    prefix+=f'mv() {{ if [ "$1" = "{C}.recovery.new" ]; then return 1; else command mv "$@"; fi; }};\n'
                subprocess.run(["bash","-n"],input=(prefix+body).encode(),check=True)
                result=subprocess.run(["bash","-c",prefix+body],input=payload,stdout=subprocess.PIPE if capture else None)
                self.assertEqual(result.returncode!=0,fail)
                return result.stdout
            self.assertEqual(r.parse_snapshot(run(r.SNAPSHOT,capture=True)),(old,cfg,version))
            off,on=r.verify_original(old,cfg,version)
            script,payload=r.install_script(old,cfg,version,new,off,on)
            # Refuse legacy flags without creating any checkpoint directory.
            (vartmp/r.BASE_FLAGS[0]).touch()
            run(script,payload,fail=True)
            self.assertFalse(R.exists());(vartmp/r.BASE_FLAGS[0]).unlink()
            # Normal recovery, old chain nonexistent.
            run(script,payload)
            self.assertEqual(T.read_bytes(),new);self.assertEqual(C.read_bytes(),off)
            self.assertEqual((R/"backup/plugin").read_bytes(),old);self.assertEqual((R/"backup/config").read_bytes(),cfg)
            self.assertEqual({p.name for p in (R/"flags").iterdir()},set(r.BASE_FLAGS))
            run(script,payload,fail=True)
            self.assertEqual((R/"backup/plugin").read_bytes(),old)
            # Simulated reboot: clear the entire temporary directory; persistent
            # flags/checkpoints still work without recreating the old backup chain.
            for p in vartmp.iterdir():p.unlink()
            ringflag=vartmp/"skeuse_metadata_ring_v1";ringflag.touch()
            run(r.mode_script("hdr-on"))
            self.assertFalse(ringflag.exists())
            self.assertEqual(C.read_bytes(),on);self.assertTrue((R/"flags"/r.HDR_FLAG).exists())
            run(r.mode_script("wide"));self.assertTrue((R/"flags"/r.WIDE_FLAG).exists())
            run(r.mode_script("trace-on"));self.assertTrue((R/"flags"/r.TRACE_FLAG).exists())
            run(r.mode_script("narrow"));self.assertFalse((R/"flags"/r.WIDE_FLAG).exists())
            run(r.mode_script("trace-off"));self.assertFalse((R/"flags"/r.TRACE_FLAG).exists())
            run(r.mode_script("hdr-off"));self.assertEqual(C.read_bytes(),off);self.assertFalse((R/"flags"/r.HDR_FLAG).exists())
            C.write_bytes(b"unrecognized external change")
            run(r.mode_script("wide"),fail=True);run(r.RESTORE,fail=True)
            C.write_bytes(off)
            run(r.RESTORE)
            self.assertEqual(T.read_bytes(),old);self.assertEqual(C.read_bytes(),cfg)
            self.assertFalse(R.exists());self.assertEqual(A.read_bytes(),encoder)
            self.assertEqual(AP.read_bytes(),b"ave launch plist")
            archives=list(R.parent.glob(R.name+".restored.*"))
            self.assertEqual(len(archives),1)
            self.assertEqual((archives[0]/"backup/plugin").read_bytes(),old)
            self.assertIn("mediaserverd",restart.read_text())
            # Fail after replacing the plugin but before replacing the plist.
            # The transaction must restore both even though the new plugin was
            # already on disk, preserve recovery backups, and not mark success.
            run(script,payload,fail=True,fail_cfg_mv=True)
            self.assertEqual(T.read_bytes(),old);self.assertEqual(C.read_bytes(),cfg)
            self.assertEqual((R/"backup/plugin").read_bytes(),old)
            self.assertFalse((R/"installed").exists())
            self.assertFalse(pathlib.Path(str(T)+".recovery.new").exists())
            self.assertFalse(pathlib.Path(str(C)+".recovery.new").exists())
    def test_reject_other_os_or_plugin(self):
        data=plistlib.dumps(fixture())
        with self.assertRaises(ValueError):r.verify_original(fake_plugin(b""),data,plistlib.dumps({"ProductVersion":"6.1.2","ProductBuildVersion":"10B146"}))
        with self.assertRaises(ValueError):r.verify_original(b"not a known plugin",data,plistlib.dumps({"ProductVersion":"6.1.4","ProductBuildVersion":"10B350"}))
if __name__=="__main__":unittest.main()
