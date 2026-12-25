#!/usr/bin/env python3
"""Original metadata-only synthetic checkpoint tests; never a real game build."""
import argparse,hashlib,importlib.util,io,json,pathlib,plistlib,struct,tarfile,tempfile,unittest
from unittest import mock
SCRIPT=pathlib.Path(__file__).resolve().parents[1]/'pack-private-encrypted-link-result.py'
spec=importlib.util.spec_from_file_location('candidate_transport_test',SCRIPT);pack=importlib.util.module_from_spec(spec);spec.loader.exec_module(pack)
def mach(kind,commands):
    body=b''.join(commands);return struct.pack('<8I',0xfeedfacf,0x0100000c,0,kind,len(commands),len(body),0,0)+body
BUILD=struct.pack('<6I',0x32,24,2,0xf0000,0x120500,0)
ENTRY=struct.pack('<IIQQ',0x80000028,24,0,0)
DNAME=b'@rpath/MoltenVK.framework/MoltenVK\0';DNAME+=b'\0'*((-len(DNAME))%8)
DYL=struct.pack('<6I',0xd,24+len(DNAME),24,0,0,0)+DNAME
class Candidate(unittest.TestCase):
    def setUp(self):
        self.t=tempfile.TemporaryDirectory();self.addCleanup(self.t.cleanup);self.work=pathlib.Path(self.t.name);project=self.work/'config/project';self.app=project/'Release-iphoneos/paintsplash.app';fw=self.app/'Frameworks/MoltenVK.framework';fw.mkdir(parents=True)
        (self.app/'paintsplash').write_bytes(mach(2,[BUILD,ENTRY]));(self.app/'paintsplash').chmod(0o755)
        (fw/'MoltenVK').write_bytes(mach(6,[BUILD,DYL]));(fw/'MoltenVK').chmod(0o755)
        (fw/'Info.plist').write_bytes(plistlib.dumps({'CFBundleExecutable':'MoltenVK','CFBundlePackageType':'FMWK'}))
        (self.app/'Info.plist').write_bytes(plistlib.dumps({'CFBundleExecutable':'paintsplash','CFBundlePackageType':'APPL','CFBundleDisplayName':'Paper Mario: Color Splash','CFBundleIdentifier':'com.example.synthetic','CFBundleSupportedPlatforms':['iPhoneOS'],'MinimumOSVersion':'15.0','UIDeviceFamily':[1,2],'CADisableMinimumFrameDurationOnPhone':True,'UIFileSharingEnabled':True,'LSSupportsOpeningDocumentsInPlace':True}))
        (self.app/'PkgInfo').write_bytes(b'APPL????');self.map=project/'fixture-arm64-linkmap.txt';self.map.write_bytes(b'original synthetic raw map\xa5\xff\n')
        inp=self.work/'input';inp.mkdir();self.archive=inp/'title.a';self.archive.write_bytes(b'original synthetic archive identity fixture');self.binding=inp/'binding.json';self.binding.write_text(json.dumps({'schema':'cs-private-binary-link-v1','stage':'binary-link-only-not-an-ipa','archive_sha256':hashlib.sha256(self.archive.read_bytes()).hexdigest(),'coverage':{'unhandled':0}}))
        self.marker=self.work/'xcode-build-succeeded.private.json';self.marker.write_text(json.dumps({'schema':'cs-native-build-succeeded-v1','app':str(self.app.resolve()),'link_map':str(self.map.resolve())}));self.binary_marker=project/'CS_PRIVATE_BINARY_LINK_ONLY.txt';self.binary_marker.write_text('No Game resources, icon')
        self.diag=self.work/'diagnostics.txt';self.diag.write_bytes(b'original synthetic private diagnostic')
        self.args=argparse.Namespace(status='proof-pending-device-binary-only',app=self.app,link_map=self.map,diagnostics=self.diag,proof=None,archive=self.archive,binding=self.binding,build_marker=self.marker,binary_marker=self.binary_marker,bundle_id='com.example.synthetic',minimum='15.0')
    def pack_result(self):
        out=io.BytesIO()
        # Only simulate the platform predicate on Linux for metadata tests.
        with mock.patch.object(pack.sys,'platform','darwin'):pack.result(self.args,out)
        return out.getvalue()
    def test_candidate_exact_order_and_no_fake_coverage(self):
        with tarfile.open(fileobj=io.BytesIO(self.pack_result()),mode='r:gz') as t:
            names=t.getnames();self.assertEqual(names[:3],['result.json','link-candidate.json','link-map.txt']);self.assertEqual(names[-1],'diagnostics.txt')
            result=json.load(t.extractfile('result.json'));raw=t.extractfile('link-candidate.json').read();candidate=json.loads(raw)
            self.assertEqual(result['status'],'proof-pending-device-binary-only');self.assertEqual(result['candidate_sha256'],hashlib.sha256(raw).hexdigest());self.assertNotIn('coverage',candidate);self.assertEqual(result['diagnostics_truncated'],False)
            self.assertEqual(t.extractfile('link-map.txt').read(),self.map.read_bytes());self.assertNotIn('link-proof.json',names);self.assertNotIn('title.a',names)
            self.assertEqual(set(names[3:-1]),{'app/paintsplash.app/'+x['path'] for x in candidate['files']});self.assertEqual(candidate['archive_path'],str(self.archive.resolve()))
    def test_no_diagnostics_when_not_approved(self):
        self.args.diagnostics=None
        with tarfile.open(fileobj=io.BytesIO(self.pack_result()),mode='r:gz') as t:
            result=json.load(t.extractfile('result.json'));self.assertFalse(result['diagnostics_included']);self.assertNotIn('diagnostics.txt',t.getnames());self.assertNotIn('diagnostics_truncated',result)
    def test_missing_success_marker_rejected(self):
        self.marker.unlink()
        with self.assertRaises((OSError,ValueError)):self.pack_result()
    def test_extra_game_file_rejected(self):
        (self.app/'Game').mkdir();(self.app/'Game/original_synthetic.bin').write_bytes(b'fixture only')
        with self.assertRaises(ValueError):self.pack_result()
    def test_wrong_binding_rejected(self):
        m=json.loads(self.binding.read_text());m['archive_sha256']='a'*64;self.binding.write_text(json.dumps(m))
        with self.assertRaisesRegex(ValueError,'binding'):self.pack_result()
    def test_symlink_map_rejected(self):
        symlink=self.map.with_name('map-link.txt');symlink.symlink_to(self.map);self.args.link_map=symlink
        with self.assertRaisesRegex(ValueError,'symlink'):self.pack_result()
if __name__=='__main__':unittest.main()
