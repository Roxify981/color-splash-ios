import importlib.util,pathlib,plistlib,struct,tempfile,unittest
spec=importlib.util.spec_from_file_location('resolve_moltenvk',pathlib.Path(__file__).with_name('resolve_moltenvk.py'));m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)


def fixture(plat=2,typ=6,cpu=0x0100000c,minimum=0xf0000):
    return struct.pack('<8I',0xfeedfacf,cpu,0,typ,1,24,0,0)+struct.pack('<6I',0x32,24,plat,minimum,0,0)

class Check(unittest.TestCase):
    def test_metadata(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)/'MoltenVK.xcframework';f=p/'ios-arm64/MoltenVK.framework';f.mkdir(parents=True)
            row={'LibraryIdentifier':'ios-arm64','LibraryPath':'MoltenVK.framework','SupportedArchitectures':['arm64'],'SupportedPlatform':'ios'}
            with (p/'Info.plist').open('wb') as h:plistlib.dump({'AvailableLibraries':[row]},h)
            with (f/'Info.plist').open('wb') as h:plistlib.dump({'CFBundleExecutable':'MoltenVK'},h)
            image=f/'MoltenVK';image.write_bytes(fixture())
            self.assertEqual(m.device_framework(p,m.version('15.0')),f)
            for bad in [fixture(plat=7),fixture(plat=1),fixture(typ=1),fixture(cpu=0x01000007),fixture(minimum=0x100000),b'!<arch>\n']:
                image.write_bytes(bad)
                with self.assertRaises(ValueError):m.device_framework(p,m.version('15.0'))
            image.write_bytes(fixture());row['SupportedPlatformVariant']='simulator'
            with (p/'Info.plist').open('wb') as h:plistlib.dump({'AvailableLibraries':[row]},h)
            with self.assertRaises(ValueError):m.device_framework(p,m.version('15.0'))
if __name__=='__main__':unittest.main()
