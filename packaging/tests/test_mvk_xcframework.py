import importlib.util
import pathlib
import plistlib
import struct
import tempfile
import unittest
PATH = pathlib.Path(__file__).resolve().parents[1] / 'check_mvk_xcframework.py'
SPEC=importlib.util.spec_from_file_location('mvk',PATH)
M=importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(M)

# Invented format headers, not a real MoltenVK binary.
def binary(platform=2, minimum=15 << 16, cpu=M.ARM64, library_type=M.MH_DYLIB, name="@rpath/MoltenVK.framework/MoltenVK"):
    raw=name.encode()+b"\0"; raw+=b"\0"*((-len(raw))%8)
    install=struct.pack("<6I",M.LC_ID_DYLIB,24+len(raw),24,0,0,0)+raw
    build=struct.pack("<6I",M.LC_BUILD_VERSION,24,platform,minimum,0,0)
    return struct.pack("<8I",0xfeedfacf,cpu,0,library_type,2,len(build+install),0,0)+build+install

class TestMVK(unittest.TestCase):
    def fixture(self,directory,**changes):
        root=pathlib.Path(directory)/'MoltenVK.xcframework'
        f=root/'ios-arm64'/'MoltenVK.framework'
        f.mkdir(parents=True)
        library={"SupportedPlatform":"ios", "SupportedArchitectures":["arm64"],
                 "LibraryIdentifier":"ios-arm64", "LibraryPath":"MoltenVK.framework"}
        library.update(changes.pop("library", {}))
        (root/"Info.plist").write_bytes(plistlib.dumps({"AvailableLibraries":[library]}))
        (f/"Info.plist").write_bytes(plistlib.dumps({"CFBundleExecutable":"MoltenVK", "CFBundlePackageType":"FMWK"}))
        (f/"MoltenVK").write_bytes(binary(**changes))
        return root
    def test_device(self):
        with tempfile.TemporaryDirectory() as d:
            path=M.check(self.fixture(d),"15.0")
            self.assertEqual(path.name,"MoltenVK.framework")
    def test_bad_platform(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"iPhoneOS"): M.check(self.fixture(d, platform=7),"15.0")
    def test_bad_minimum(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"requires"): M.check(self.fixture(d, minimum=16<<16),"15.0")
    def test_wrong_arch(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"ARM64"): M.check(self.fixture(d,cpu=0x01000007),"15.0")
    def test_bad_install_name(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"install name"): M.check(self.fixture(d,name="/tmp/libMoltenVK.dylib"),"15.0")
    def test_static_framework(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"dynamic"): M.check(self.fixture(d,library_type=1),"15.0")
    def test_declared_simulator(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"physical iOS slice"): M.check(self.fixture(d,library={"SupportedPlatformVariant":"simulator"}),"15.0")
if __name__=='__main__': unittest.main()
