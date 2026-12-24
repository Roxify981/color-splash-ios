import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

spec=importlib.util.spec_from_file_location('ioscheck',Path(__file__).resolve().parents[1]/'cmake/check_ios_archive.py'); check=importlib.util.module_from_spec(spec); spec.loader.exec_module(check)

def obj(platform=2,cpu=0x0100000c, subtype=0, minimum=0xf0000, filetype=1):
    return struct.pack('<8I',0xfeedfacf,cpu,subtype,filetype,1,24,0,0)+struct.pack('<6I',0x32,24,platform,minimum,0,0)

def member(data,name=b'unit.o/'):
    header=name.ljust(16)+b'0'.ljust(12)+b'0'.ljust(6)+b'0'.ljust(6)+b'100644'.ljust(8)+str(len(data)).encode().ljust(10)+b'`\n'
    assert len(header)==60
    return header+data+(b'\n' if len(data)%2 else b'')

class IOSArchive(unittest.TestCase):
    def check(self, raw):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'sample.a';p.write_bytes(raw)
            return check.check_archive(p,check.version('15.0'))
    def test_valid(self):
        self.assertEqual(self.check(b'!<arch>\n'+member(b'x',b'__.SYMDEF')+member(obj())+member(b'alpha.o\0'+obj(),b'#1/8')),2)
    def test_wrong_platform_and_members(self):
        for o in [obj(platform=1),obj(platform=7),obj(cpu=0x01000007),obj(subtype=2),obj(minimum=0x100000),obj(filetype=6),b'text',obj()[:30],obj()[:-1]]:
            with self.subTest(o=o):
                with self.assertRaises(check.FormatError): self.check(b'!<arch>\n'+member(o))
        for a in [b'!<thin>\n',b'!<arch>\n',b'!<arch>\n'+member(obj())[:-5]]:
            with self.assertRaises(check.FormatError): self.check(a)
    def test_version(self):
        self.assertEqual(check.version('17.1.3'),0x110103)
        for v in ['17.256','-1','15.0.0.1','x']:
            with self.assertRaises(check.FormatError): check.version(v)

if __name__=='__main__': unittest.main()
