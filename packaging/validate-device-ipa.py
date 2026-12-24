#!/usr/bin/env python3
"""Validate a thin ARM64 iPhoneOS signed app package without extracting the ZIP."""
import pathlib
import plistlib
import struct
import sys
import zipfile

DISPLAY_NAME = "Paper Mario: Color Splash"
ARM64 = 0x0100000C
LC_BUILD_VERSION = 0x32
LC_VERSION_MIN_IPHONEOS = 0x25

def expect(value, message):
    if not value:
        raise ValueError(message)

def check_executable(stream):
    # Device export from current Xcode Release normally has a thin ARM64 executable.
    head = stream.read(32)
    expect(len(head) == 32, "truncated Mach-O header")
    expect(head[:4] == b"\xcf\xfa\xed\xfe", "expected thin little-endian 64-bit Mach-O")
    _, cputype, _, filetype, ncmds, sizeofcmds, _, _ = struct.unpack("<8I", head)
    expect(cputype == ARM64 and filetype == 2, "expected ARM64 executable Mach-O")
    expect(0 < ncmds <= 65536 and 8 * ncmds <= sizeofcmds <= 32 * 1024 * 1024,
           "invalid load command table size")
    data = stream.read(sizeofcmds)
    expect(len(data) == sizeofcmds, "truncated load command table")
    offset = 0
    platform_commands = []
    legacy_ios = False
    for _ in range(ncmds):
        expect(offset + 8 <= len(data), "invalid Mach-O load command offset")
        cmd, size = struct.unpack_from("<II", data, offset)
        expect(size >= 8 and size % 8 == 0 and size <= len(data) - offset,
               "invalid Mach-O load command size")
        if cmd == LC_BUILD_VERSION:
            expect(size >= 24, "truncated LC_BUILD_VERSION")
            platform_commands.append(struct.unpack_from("<I", data, offset + 8)[0])
        if cmd == LC_VERSION_MIN_IPHONEOS:
            expect(size >= 16, "truncated LC_VERSION_MIN_IPHONEOS")
            legacy_ios = True
        offset += size
    expect(offset == sizeofcmds, "misaligned Mach-O load command table")
    expect(platform_commands == [2] or (not platform_commands and legacy_ios),
           "not an iPhoneOS device executable")

def validate(path):
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        expect(len(names) == len(set(names)), "duplicate IPA entries")
        for name in names:
            p = pathlib.PurePosixPath(name)
            expect(not p.is_absolute() and ".." not in p.parts and "\\" not in name,
                   "invalid IPA entry path")
        apps = {p.parts[1] for n in names if len((p := pathlib.PurePosixPath(n)).parts) >= 2
                and p.parts[0] == "Payload" and p.parts[1].endswith(".app")}
        expect(len(apps) == 1, "expected exactly one primary app in Payload")
        root = "Payload/" + apps.pop() + "/"
        info_path = root + "Info.plist"
        expect(info_path in names and z.getinfo(info_path).file_size <= 1024 * 1024,
               "missing or invalid Info.plist")
        info = plistlib.loads(z.read(info_path))
        expect(info.get("CFBundlePackageType") == "APPL", "not an app bundle")
        expect(info.get("CFBundleDisplayName") == DISPLAY_NAME, "incorrect Home Screen name")
        expect(isinstance(info.get("CFBundleSupportedPlatforms"), list)
               and info["CFBundleSupportedPlatforms"] == ["iPhoneOS"],
               "not an iPhoneOS application")
        expect(info.get("CADisableMinimumFrameDurationOnPhone") is True,
               "missing Boolean ProMotion opt-in")
        executable = info.get("CFBundleExecutable")
        expect(isinstance(executable, str) and executable not in ("", ".", "..")
               and "/" not in executable and "\\" not in executable,
               "invalid bundle executable name")
        expect(root + executable in names, "missing bundle executable")
        with z.open(root + executable) as binary:
            check_executable(binary)
        expect(root + "Assets.car" in names and z.getinfo(root + "Assets.car").file_size > 0,
               "missing compiled asset catalog")
        for entry in ("embedded.mobileprovision", "_CodeSignature/CodeResources"):
            expect(root + entry in names and z.getinfo(root + entry).file_size > 0,
                   "missing signing package material")
        expect(z.testzip() is None, "invalid ZIP entry CRC")
    print("IPA structure passed: ARM64 iPhoneOS, app metadata, assets, signing materials present.")
    print("This does not verify signature trust, the provisioned device, game boot or gameplay.")

if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: validate-device-ipa.py APP.ipa")
    try:
        validate(sys.argv[1])
    except (ValueError, OSError, KeyError, zipfile.BadZipFile, plistlib.InvalidFileException) as e:
        sys.exit(f"IPA invalid: {e}")
