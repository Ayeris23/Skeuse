# SPDX-License-Identifier: GPL-2.0-or-later
"""Fingerprint current v1.5 hot paths, not the obsolete AE v1 baseline."""
import hashlib
from pathlib import Path
import unittest

class RoleScope(unittest.TestCase):
    def test_inherited_switch_paths(self):
        s=(Path(__file__).resolve().parents[1]/"src/h6isp_mediacapture.c").read_text()
        for start,end,digest in (
            ("typedef struct H6Stream {","} H6Stream;","e2b9b492c653f53dfc142031e86635261705e92fc4911ecc0585446621c7f864"),
            ("static void on_frame_done(void *refcon, kern_return_t result, void **args, uint32_t numArgs) {","/* Stream Start / Stop","a9c2cecce5420bfc9671c7f021e1529494604e2d2dc0569fdc9aea480bb1b080"),
            ("static OSStatus h6_stream_stop(FigCaptureStreamRef streamRef) {","/* Stream Properties & Lifecycle","afa500d4fe1c9be63655f2f95a8592192772886df38aa1dc45fdda9cf3fb1547"),
            ("static unsigned switch_pending_locked(H6Stream *st) {","static void recycle_free_slots_locked(H6Stream *st) {","eab642ebc7991a682a5b1e52c744dd2d068d9363a94a71e26ee260d128a7cd00"),
        ):
            i=s.index(start)
            self.assertEqual(hashlib.sha256(s[i:s.index(end,i)].encode()).hexdigest(),digest)

if __name__=="__main__":
    unittest.main()
