#!/usr/bin/env python3
"""Synthetic Apple-style report byte regressions; no real title or SDK build."""
import importlib.util,pathlib,sys,tempfile,unittest
SCRIPT=pathlib.Path(__file__).resolve().parents[1]/'check-private-binary-link.py'
spec=importlib.util.spec_from_file_location('proof_report_test',SCRIPT);p=importlib.util.module_from_spec(spec);spec.loader.exec_module(p)
class Reports(unittest.TestCase):
    def test_lossless_subprocess(self):
        raw=b'public report ASCII\xa5\xff\n';txt=p.command([sys.executable,'-c','import sys;sys.stdout.buffer.write('+repr(raw)+')'])
        self.assertEqual(txt.encode('utf-8','surrogateescape'),raw)
    def fixture(self,root):
        archive=root/'title.a';archive.write_bytes(b'original synthetic archive for provenance only')
        link=root/'fixture.map';lines=[b'# Arch: arm64',b'# Object files:',f'[ 1] {archive}(table.o)'.encode(),b'[ 2] /public/runtime/native.o',b'[ 3] /public/runtime/unrelated-\xa5.o',b'# Symbols:']
        for i,name in enumerate(sorted(p.ROOTS|{'_f_12345678'})):lines.append(f'0x{i+1024:X} 0x4 [ 1] {name}'.encode())
        for i,name in enumerate(['_imp_public_Fixture','_site_12345678','_known_fixture_runtime']):lines.append(f'0x{i+2048:X} 0x4 [ 2] {name}'.encode())
        lines.append(b'0x3000 0x4 [ 3] _unrelated_\xa5\xff');lines.append(b'# Dead Stripped Symbols:')
        raw=b'\n'.join(lines)+b'\n';link.write_bytes(raw);return link,archive,raw
    def verify(self,f,a):return p.linkmap(f,a,{'_f_12345678'},{'_imp_public_Fixture'},{'_site_12345678'},{'_known_fixture_runtime'})
    def test_unrelated_invalid_bytes_preserved(self):
        with tempfile.TemporaryDirectory() as d:
            f,a,raw=self.fixture(pathlib.Path(d));self.assertEqual(self.verify(f,a),{'roots':7,'guest_functions':1,'function_imports':1,'native_sites':1,'runtime_helpers':1,'external_runtime':3});self.assertEqual(f.read_bytes(),raw)
    def test_modified_expected_token_rejected(self):
        with tempfile.TemporaryDirectory() as d:
            f,a,raw=self.fixture(pathlib.Path(d));f.write_bytes(raw.replace(b'_f_12345678',b'_f_1234567\xa5'))
            with self.assertRaisesRegex(ValueError,'AOT'):self.verify(f,a)
    def test_duplicate_provenance_and_arch_rejected(self):
        with tempfile.TemporaryDirectory() as d:
            f,a,raw=self.fixture(pathlib.Path(d))
            for changed in (raw.replace(b'# Object files:',b'# Object files:\n[ 1] /public/wrong.o'),b'# Arch: arm64\n'+raw):
                f.write_bytes(changed)
                with self.assertRaisesRegex(ValueError,'duplicate'):self.verify(f,a)
if __name__=='__main__':unittest.main()
