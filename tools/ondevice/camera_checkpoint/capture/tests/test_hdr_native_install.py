# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline verification of the persistent upgrade and actual shell transaction."""
import pathlib, plistlib, subprocess, sys, tempfile, unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
import hdr_native as h
import receive as rx

class NativeInstall(unittest.TestCase):
    def test_plist_only_appends_library(self):
        d={"Label":h.LABEL,"ProgramArguments":["/usr/sbin/mediaserverd"],"UserName":"mobile",
           "KeepAlive":True,"EnvironmentVariables":{"DYLD_INSERT_LIBRARIES":"/usr/lib/other.dylib:"+h.COMPAT,"OTHER":"keep"}}
        for fmt in (plistlib.FMT_XML,plistlib.FMT_BINARY):
            raw=plistlib.dumps(d,fmt=fmt)
            patched,user=h.patched_plist(raw)
            self.assertEqual(user,"mobile")
            candidate=plistlib.loads(patched)
            self.assertEqual(candidate["EnvironmentVariables"]["DYLD_INSERT_LIBRARIES"],d["EnvironmentVariables"]["DYLD_INSERT_LIBRARIES"]+":"+h.LIB)
            candidate["EnvironmentVariables"]["DYLD_INSERT_LIBRARIES"]=d["EnvironmentVariables"]["DYLD_INSERT_LIBRARIES"]
            self.assertEqual(candidate,d)
            with self.assertRaises(ValueError):h.patched_plist(patched)

    def test_commit_restore_and_rollback(self):
        for fail in (False,True):
            with tempfile.TemporaryDirectory() as tmp:
                b=pathlib.Path(tmp);root=b/"recovery";n=b/"native";trial=root/"metadata-continuous-v1.6";bak=root/"backup"
                for d in (n,trial,bak):d.mkdir(parents=True)
                target=b/"target";media=b/"mediaserverd.plist";version=b/"version"
                old=b"[metadata-continuous-v1.6] old";new=old+b" [native-hdr-gains-v1]"
                original=b"old plist";patched=b"new plist";gpu=b"[hdrgpu-native-v1]"
                files={target:old,root/"deployed.plugin":old,trial/"trial.plugin":old,n/"previous.plugin":old,n/"trial.plugin":new,
                       media:original,n/"original.plist":original,n/"media.plist":patched,n/"expected.dylib":gpu,
                       n/"libSkeuSEHDRCompat.dylib":gpu,version:b"version",bak/"version":b"version",b/"service":b"running"}
                for p,data in files.items():p.write_bytes(data)
                prefix=f"""set -e
root='{root}'
n='{n}'
trial='{trial}'
bak='{bak}'
target='{target}'
media='{media}'
version='{version}'
lib='{n}/libSkeuSEHDRCompat.dylib'
job_present() {{ test -f '{b}/service'; }}
launchctl() {{ case "$1" in unload) rm -f '{b}/service';; load) touch '{b}/service';; start) :;; esac; }}
chown() {{ :; }}
killall() {{ :; }}
sleep() {{ :; }}
"""
                # Fail exactly the first mirror rename; rollback may use the same staging path.
                if fail:prefix+=f'''mv() {{ if [ "$1" = "{root}/deployed.hdrnative.new" ] && [ ! -e "{b}/failed" ]; then touch "{b}/failed"; return 1; fi; command mv "$@"; }}
'''
                def run(body):
                    actual=body.replace("/bin/launchctl","launchctl").replace("/private/var/tmp",str(b/"tmp"))
                    subprocess.run(["sh","-n"],input=(prefix+actual).encode(),check=True)
                    return subprocess.run(["sh","-c",prefix+actual],capture_output=True)
                result=run(h.COMMIT)
                self.assertEqual(bool(result.returncode),fail,result.stderr)
                self.assertEqual(target.read_bytes(),old if fail else new)
                self.assertEqual((root/"deployed.plugin").read_bytes(),old if fail else new)
                self.assertEqual(media.read_bytes(),original if fail else patched)
                self.assertTrue((b/"service").exists())
                if not fail:
                    self.assertTrue((n/"installed").exists())
                    self.assertTrue((n/"enabled").exists())
                # Restore works both after a successful transaction or verified partial rollback.
                # Ignore only the unrelated diagnostic/persistence guard in the sandbox.
                restored=run(h.RESTORE[len(h.QUIET):])
                self.assertEqual(restored.returncode,0,restored.stderr)
                self.assertEqual(target.read_bytes(),old)
                self.assertEqual(media.read_bytes(),original)
                self.assertFalse(n.exists())
                self.assertTrue((b/"service").exists())

if __name__=="__main__":unittest.main()
