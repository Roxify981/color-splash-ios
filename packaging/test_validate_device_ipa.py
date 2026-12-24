#!/usr/bin/env python3
"""Synthetic parser-unit tests only; fixtures are not real game or app executables."""
import importlib.util
import io
import pathlib
import plistlib
import struct
import tempfile
import unittest
import zipfile

script = pathlib.Path(__file__).with_name("validate-device-ipa.py")
spec = importlib.util.spec_from_file_location("validator", script)
validator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(validator)

def header(platform=2, cpu=validator.ARM64):
    # Synthetic headers test the parser branches, not genuine Mach-O execution.
    return struct.pack("<8I", 0xFEEDFACF, cpu, 0, 2, 1, 24, 0, 0) + \
           struct.pack("<6I", 0x32, 24, platform, 0, 0, 0)

class Tests(unittest.TestCase):
    def test_device_header(self):
        validator.check_executable(io.BytesIO(header()))
    def test_simulator_header(self):
        with self.assertRaises(ValueError):
            validator.check_executable(io.BytesIO(header(platform=7)))
    def test_intel_header(self):
        with self.assertRaises(ValueError):
            validator.check_executable(io.BytesIO(header(cpu=0x01000007)))
    def test_truncated_header(self):
        with self.assertRaises(ValueError):
            validator.check_executable(io.BytesIO(header()[:-1]))
    def fixture(self, directory, changes=None, remove=None):
        p = pathlib.Path(directory) / "synthetic.unit-test.zip"
        info = {
            "CFBundlePackageType": "APPL",
            "CFBundleDisplayName": validator.DISPLAY_NAME,
            "CFBundleSupportedPlatforms": ["iPhoneOS"],
            "CFBundleExecutable": "TestParser",
            "CADisableMinimumFrameDurationOnPhone": True,
        }
        info.update(changes or {})
        entries = {"Info.plist": plistlib.dumps(info), "TestParser": header(),
                   "Assets.car": b"test", "embedded.mobileprovision": b"test",
                   "_CodeSignature/CodeResources": b"test"}
        if remove:
            entries.pop(remove)
        with zipfile.ZipFile(p, "w") as z:
            for name, data in entries.items():
                z.writestr("Payload/Synthetic.app/" + name, data)
        return p
    def test_synthetic_complete_structure(self):
        with tempfile.TemporaryDirectory() as d:
            validator.validate(self.fixture(d))
    def test_missing_provisioning(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(ValueError):
                validator.validate(self.fixture(d, remove="embedded.mobileprovision"))
    def test_wrong_name(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(ValueError):
                validator.validate(self.fixture(d, changes={"CFBundleDisplayName": "Wrong"}))
    def test_pro_motion_string(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(ValueError):
                validator.validate(self.fixture(d, changes={"CADisableMinimumFrameDurationOnPhone": "YES"}))

if __name__ == '__main__':
    unittest.main()
