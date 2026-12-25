#!/usr/bin/env python3
"""Original signer-normalization fixture using the exact production ZIP writer.

This tests a realistic empty-directory omission, not a real signing utility or
game boot. No actual title/IPA, protected asset, native executable, or secret is
opened. The C++ probe invokes the same helper compiled into the app.
"""
import importlib.util
import io
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT=Path(__file__).resolve().parents[1]
ASSEMBLER=ROOT/"packaging/assemble-private-unsigned-ipa.py"
spec=importlib.util.spec_from_file_location("cs_startup_package_fixture",ASSEMBLER)
assert spec is not None and spec.loader is not None
pack=importlib.util.module_from_spec(spec)
sys.modules[spec.name]=pack
spec.loader.exec_module(pack)
APP="Payload/Fixture.app/"

def raw_fixture(extra=None):
    # Same production writer and explicit empty patch-directory convention
    # used by the delivered package, only small artificial text files.
    output=io.BytesIO()
    w=pack.RawZip64(output)
    for n in ("Payload/",APP,APP+"Game/",APP+"Game/code/",APP+"Game/content/",APP+"Game/meta/",APP+"FixedPatches/"):
        w.directory(n)
    for n in ("Info.plist","Fixture","Game/code/main.rpx","Game/content/sample.data","Game/meta/meta.xml"):
        w.bytes(APP+n,("original synthetic "+n).encode("utf8"))
    if extra is not None:w.bytes(APP+"FixedPatches/"+extra,b"original fixture only")
    w.close()
    return output.getvalue()

def drop_explicit_directory_entries(raw):
    # Many ZIP extract/repack/signing tools reconstruct directories solely
    # from ordinary files. This normalization models that documented class
    # of operation without pretending to be the user's actual signer.
    out=io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(raw)) as source, zipfile.ZipFile(out,"w") as normalized:
        for row in source.infolist():
            if not row.is_dir():normalized.writestr(row,source.read(row))
    return out.getvalue()

class FrozenPatchSigningTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.root=Path(cls.temp.name)
        compiler=shlex.split(os.environ.get("CXX","c++"))
        if not compiler or shutil.which(compiler[0]) is None:
            raise unittest.SkipTest("portable C++ compiler unavailable")
        cls.probe=cls.root/"startup-probe"
        subprocess.run([*compiler,"-std=c++17","-Wall","-Wextra","-Werror","-pedantic",
                        "-I"+str(ROOT/"Runtime/PaintSplashIOS"),"-I"+str(ROOT/"QA"),
                        str(ROOT/"QA/test_frozen_patch_dir.cpp"),"-o",str(cls.probe)],check=True)

    def inspect(self,root):
        return subprocess.check_output([str(self.probe),"--inspect",str(root)],text=True).strip()

    def extract_fixture(self,raw,subdir):
        target=self.root/subdir
        target.mkdir()
        with zipfile.ZipFile(io.BytesIO(raw)) as z:
            self.assertIsNone(z.testzip())
            # All generated test paths are fixed above.
            z.extractall(target)
        return target/"Payload/Fixture.app"

    def test_real_entry_uses_verified_guard_before_runtime(self):
        # Integration source check: the tested helper is on the actual title
        # startup path, not disconnected test-only code. This is not runtime
        # execution of UIKit / boot_runtime.
        src=(ROOT/"Runtime/PaintSplashIOS/CSIOSApp.mm").read_text(encoding="utf8")
        begin=src.index("- (void)viewDidAppear:")
        end=src.index("- (void)finishNativeSaveGrace:",begin)
        body=src[begin:end]
        guard=body.index("inspectFrozenPatchDirectory(filePath(bundle))")
        invalid=body.index("patchDirectory==colorsplash::FrozenPatchDirectoryState::Invalid")
        alert=body.index("The signed build has an unexpected external code-patch folder. A matching private AOT build is required.")
        packs=body.index("config::packs_dir=filePath(frozenPacks)")
        prepare=body.index("prepareForNativeBoot")
        boot=body.index("boot_runtime();")
        self.assertLess(guard,invalid);self.assertLess(invalid,alert)
        self.assertLess(alert,packs);self.assertLess(packs,prepare);self.assertLess(prepare,boot)
        self.assertIn('URLByAppendingPathComponent:@"FixedPatches" isDirectory:YES',body)
        self.assertNotIn("contentsOfDirectoryAtURL:frozenPacks",body)
        self.assertEqual(body.count("config::packs_dir="),1)
        self.assertLess(src.index('setenv("PAINTSPLASH_UNCAPPED","0",1)'),src.index("return UIApplicationMain"))
    def test_exact_guard_invalid_paths(self):
        run=subprocess.check_output([str(self.probe)],text=True)
        self.assertIn("PASS original synthetic guard",run)

    def test_signing_normalization_regression(self):
        raw=raw_fixture()
        with zipfile.ZipFile(io.BytesIO(raw)) as z:
            self.assertTrue(z.getinfo(APP+"FixedPatches/").is_dir())
            self.assertEqual([n for n in z.namelist() if n.startswith(APP+"FixedPatches/")],[APP+"FixedPatches/"])
        original=self.extract_fixture(raw,"original")
        self.assertEqual(self.inspect(original),"Empty old-accept")
        normalized=drop_explicit_directory_entries(raw)
        signed_shape=self.extract_fixture(normalized,"signer-normalized")
        self.assertFalse((signed_shape/"FixedPatches").exists())
        for n in ("Info.plist","Fixture","Game/code/main.rpx","Game/content/sample.data","Game/meta/meta.xml"):
            self.assertEqual((original/n).read_bytes(),(signed_shape/n).read_bytes())
        # Confirm old preflight would reject unchanged game/code data, then
        # real corrected production helper accepts only genuine child absence.
        self.assertEqual(self.inspect(signed_shape),"Missing old-reject")
        self.assertFalse((signed_shape/"FixedPatches").exists())

    def test_nonempty_preserved_and_rejected(self):
        for i,name in enumerate(("enabled.txt",".hidden")):
            raw=drop_explicit_directory_entries(raw_fixture(name))
            bundle=self.extract_fixture(raw,f"bad{i}")
            self.assertTrue((bundle/"FixedPatches"/name).is_file())
            self.assertEqual(self.inspect(bundle),"Invalid old-reject")

if __name__=="__main__":unittest.main()
