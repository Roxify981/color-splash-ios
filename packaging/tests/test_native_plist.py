import pathlib,plistlib,unittest
FILE=pathlib.Path(__file__).resolve().parents[1]/'NativeAppInfo.plist'
class NativeInfoTests(unittest.TestCase):
    def test_expected_metadata(self):
        info=plistlib.loads(FILE.read_bytes())
        self.assertEqual(info['CFBundleDisplayName'],'Paper Mario: Color Splash')
        self.assertEqual(info['CFBundleIdentifier'],'$(PRODUCT_BUNDLE_IDENTIFIER)')
        self.assertNotIn('UIApplicationSceneManifest',info)
        self.assertTrue(info['LSRequiresIPhoneOS'])
        for key in ('CADisableMinimumFrameDurationOnPhone','UIFileSharingEnabled','LSSupportsOpeningDocumentsInPlace'):
            self.assertIs(info[key],True)
        expected={'UIInterfaceOrientationLandscapeLeft','UIInterfaceOrientationLandscapeRight'}
        self.assertEqual(set(info['UISupportedInterfaceOrientations']),expected)
        self.assertEqual(set(info['UISupportedInterfaceOrientations~ipad']),expected)
if __name__=='__main__':unittest.main()
