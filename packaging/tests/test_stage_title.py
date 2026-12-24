from importlib.util import spec_from_file_location,module_from_spec
import pathlib
import tempfile
import unittest
from unittest.mock import patch
from collections import namedtuple
import zipfile
path=pathlib.Path(__file__).resolve().parents[1]/"stage-title.py"
spec=spec_from_file_location("stage",path); mod=module_from_spec(spec); spec.loader.exec_module(mod)
class StageTests(unittest.TestCase):
    def test_nested_and_output(self):
        with tempfile.TemporaryDirectory() as d:
            base=pathlib.Path(d); src=base/"synthetic.zip"; out=base/"private"
            with zipfile.ZipFile(src,"w") as z:
                for n in ("code/main.rpx","content/foo","meta/meta.xml","unrelated.txt"):
                    z.writestr("Title/"+n,b"placeholder")
            n,v=mod.stage(src,out)
            self.assertEqual((n,v),(3,33)); self.assertEqual((out/"content/foo").read_bytes(),b"placeholder")
            self.assertFalse((out/"unrelated.txt").exists())
            with self.assertRaises(ValueError): mod.stage(src,out)
    def test_required_layout(self):
        with tempfile.TemporaryDirectory() as d:
            base=pathlib.Path(d); src=base/"synthetic.zip"
            with zipfile.ZipFile(src,"w") as z: z.writestr("f.wua",b"not a title")
            with self.assertRaises(ValueError): mod.stage(src,base/"output")
            self.assertFalse((base/"output").exists())
    def test_limit(self):
        with tempfile.TemporaryDirectory() as d:
            base=pathlib.Path(d); src=base/"synthetic.zip"
            with zipfile.ZipFile(src,"w") as z:
                for n in ("code/main.rpx","content/f","meta/meta.xml"): z.writestr(n,b"test")
            with self.assertRaises(ValueError): mod.stage(src,base/"out",9)
            self.assertFalse((base/"out").exists())
    def test_storage_reserve(self):
        with tempfile.TemporaryDirectory() as d:
            base=pathlib.Path(d); src=base/"synthetic.zip"; out=base/"out"
            with zipfile.ZipFile(src,"w") as z:
                for n in ("code/main.rpx","content/f","meta/meta.xml"): z.writestr(n,b"test")
            usage=namedtuple("Usage","total used free")
            with patch.object(mod.shutil,"disk_usage",return_value=usage(1000,980,20)):
                with self.assertRaisesRegex(OSError,"12 staged bytes.*10 build reserve"):
                    mod.stage(src,out,reserve_bytes=10)
                self.assertFalse(out.exists())
                self.assertEqual(mod.stage(src,out,reserve_bytes=8),(3,12))
