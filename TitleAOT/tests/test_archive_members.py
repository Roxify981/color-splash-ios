#!/usr/bin/env python3
"""Title-free archive metadata fixtures for Darwin libtool/LLVM ar formats."""
import pathlib,struct,sys,tempfile,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
from archive_ios import verify_archive_members

def device_object(platform=2,tail=b''):
    # Original tiny metadata-only object: no game functions, assets or code.
    return struct.pack('<8I',0xfeedfacf,0x100000c,0,1,2,48,0,0)+struct.pack('<6I',0x32,24,platform,0xf0000,0x120500,0)+struct.pack('<6I',2,24,80,0,80,0)+tail

def record(name,payload,extended=True,fill=False):
    n=name.encode('ascii')
    if extended:
        length=((len(n)+7)//8)*8+4
        body=n.ljust(length,b'\x00')+payload+(b'\n'*((-len(payload))%8) if fill else b'')
        field=('#1/'+str(length)).encode()
    else:
        body=payload;field=n
    header=field.ljust(16)+b'0'.ljust(12)+b'0'.ljust(6)+b'0'.ljust(6)+b'644'.ljust(8)+str(len(body)).encode().ljust(10)+b'`\n'
    return header+body+(b'\n' if len(body)%2 else b'')

def index(name='__.SYMDEF SORTED',ext=True):
    return record(name,bytes(8),extended=ext)

class ArchiveTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.root=pathlib.Path(self.tmp.name);self.archive=self.root/'fixture.a'
        self.obj=self.root/('m_'+'0'*40+'_'+'1'*16+'.o');self.obj.write_bytes(device_object(tail=b'X'))
        self.table=self.root/'cs_static_table.o';self.table.write_bytes(device_object())
        self.expected=[self.obj,self.table];self.o=record(self.obj.name,self.obj.read_bytes(),fill=True);self.t=record(self.table.name,self.table.read_bytes(),fill=True)
    def tearDown(self):self.tmp.cleanup()
    def verify(self,payload,expected=None):
        self.archive.write_bytes(b'!<arch>\n'+payload)
        return verify_archive_members(self.archive,self.expected if expected is None else expected)
    def test_apple_sorted_index_and_alignment(self):self.assertEqual(self.verify(index()+self.o+self.t),2)
    def test_member_order_and_64_index(self):self.assertEqual(self.verify(index('__.SYMDEF_64 SORTED')+self.t+self.o),2)
    def test_llvm_style_unpadded_members(self):self.assertEqual(self.verify(index('__.SYMDEF',False)+record(self.obj.name,self.obj.read_bytes())+record(self.table.name,self.table.read_bytes())),2)
    def test_duplicate_and_unknown_members(self):
        for bad in [index()+self.o+self.o+self.t,index()+self.o+self.t+record('extra.o',device_object()),index()+index()+self.o+self.t,index('not-an-index')+self.o+self.t,self.o+index()+self.t]:
            with self.assertRaises(ValueError):self.verify(bad)
    def test_missing_and_truncated(self):
        for bad in [index()+self.o,index()+self.o+self.t[:-1],index()+self.o+self.t+b'junk']:
            with self.assertRaises(ValueError):self.verify(bad)
    def test_bad_data_or_fill(self):
        for r in [record(self.obj.name,self.obj.read_bytes()[:-1]+b'Y',fill=True),record(self.obj.name,self.obj.read_bytes()+b'\x00'*7),record(self.obj.name,self.obj.read_bytes()+b'\n'*8)]:
            with self.assertRaises(ValueError):self.verify(index()+r+self.t)
    def test_wrong_platform_even_if_bytes_match(self):
        self.obj.write_bytes(device_object(platform=7));bad=record(self.obj.name,self.obj.read_bytes(),fill=True)
        with self.assertRaises(ValueError):self.verify(index()+bad+self.t)
    def test_reject_missing_index(self):
        with self.assertRaises(ValueError):self.verify(self.o+self.t)
    def test_duplicate_expected(self):
        with self.assertRaises(ValueError):self.verify(index()+self.o+self.t,[self.obj,self.obj,self.table])

if __name__=='__main__':unittest.main()
