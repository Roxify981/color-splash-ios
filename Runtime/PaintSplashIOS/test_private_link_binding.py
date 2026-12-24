#!/usr/bin/env python3
"""Original synthetic identity-binding tests; no title, real archive or SDK."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from private_link_binding import FILES

SCRIPT = Path(__file__).with_name("private_link_binding.py")

class BindingTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        r=Path(self.temp.name)
        self.game=r/"Game";(self.game/"code").mkdir(parents=True)
        (self.game/"content").mkdir();(self.game/"meta").mkdir()
        (self.game/"code/main.rpx").write_bytes(b"synthetic identity only")
        rpx=hashlib.sha256((self.game/"code/main.rpx").read_bytes()).hexdigest()
        self.archive=r/"archive.a";self.archive.write_bytes(b"synthetic binder test only")
        self.manifest=r/"manifest";self.manifest.write_text("CS_AOT_V1\ntarget arm64-apple-ios15.0\nrpx "+rpx+"\nentry 12345678\npatch "+"a"*64+"\nfunction 12345678 synthetic_f\nimport 10000000 10000000 1 test function synthetic_imp\nimport 20000000 20000000 0 test data -\nobject module.o\n")
        self.summary=r/"summary.json";self.summary.write_text(json.dumps(dict(manifest_sha256=hashlib.sha256(self.manifest.read_bytes()).hexdigest(),unhandled=0,site_reference_count=6,functions=1,imports=2,modules=1)))
        self.hooks=r/"hooks";self.hooks.mkdir()
        for name in FILES:(self.hooks/name).write_text("synthetic hook identity only\n")
        for n,base,count in (("native_settings_site_receipt.json",0x12340000,4),("tutorial_site_receipt.json",0x87650000,2)):
            (self.hooks/n).write_text(json.dumps({"rpx_sha256":rpx,"sites":[{"address":f"0x{base+i*4:08X}"} for i in range(count)]}))
        self.binding=r/"binding.json"
    def tearDown(self):self.temp.cleanup()
    def cmd(self,*parts):
        return subprocess.run([sys.executable,str(SCRIPT),*map(str,parts)],capture_output=True,text=True)
    def create(self):
        return self.cmd("create","--archive",self.archive,"--manifest",self.manifest,"--aot-summary",self.summary,"--game-root",self.game,"--settings",self.hooks,"--output",self.binding)
    def verify(self):
        return self.cmd("verify","--archive",self.archive,"--settings",self.hooks,"--binding",self.binding)
    def test_exact_binding_rejects_changed_inputs(self):
        self.assertEqual(self.create().returncode,0)
        self.assertEqual(self.verify().returncode,0)
        self.assertNotEqual(self.create().returncode,0) # no overwrite
        self.archive.write_bytes(b"changed")
        self.assertNotEqual(self.verify().returncode,0)
    def test_private_hook_mutation_rejected(self):
        self.assertEqual(self.create().returncode,0)
        (self.hooks/"CSNativeTutorialGuest.cpp").write_text("changed")
        self.assertNotEqual(self.verify().returncode,0)
    def test_wrong_title_cannot_bind(self):
        (self.game/"code/main.rpx").write_bytes(b"different local identity")
        self.assertNotEqual(self.create().returncode,0)
        self.assertFalse(self.binding.exists())
if __name__=="__main__":unittest.main()
