#!/usr/bin/env python3
"""Check a MoltenVK dynamic XCFramework's actual physical iOS slice; no extraction or mutation."""
import argparse
import pathlib
import plistlib
import struct
import sys

ARM64 = 0x0100000c
MH_DYLIB = 6
LC_BUILD_VERSION = 0x32
LC_ID_DYLIB = 0xd

def require(ok, message):
    if not ok:
        raise ValueError(message)

def packed_version(s):
    parts = str(s).split(".")
    require(1 <= len(parts) <= 3 and all(p.isdecimal() for p in parts), "bad deployment version")
    fields = [int(p) for p in parts] + [0] * (3-len(parts))
    require(fields[0] <= 65535 and fields[1] <= 255 and fields[2] <= 255, "invalid version")
    return (fields[0] << 16) | (fields[1] << 8) | fields[2]

def version_text(v):
    return f"{v >> 16}.{(v >> 8) & 255}.{v & 255}"

def safe_child(root, value):
    require(isinstance(value, str) and value not in ("", ".", ".."), "invalid XCFramework entry name")
    p = pathlib.PurePosixPath(value)
    require(len(p.parts) == 1 and not p.is_absolute() and "\\" not in value, "unsafe XCFramework entry")
    return root / value

def inspect_macho(path, deployment):
    with path.open("rb") as f:
        header = f.read(32)
        require(len(header) == 32 and header[:4] == b"\xcf\xfa\xed\xfe", "expected thin little-endian device Mach-O")
        _, cpu, subtype, filetype, count, bytecount, _, _ = struct.unpack("<8I", header)
        require(cpu == ARM64 and (subtype & 0xffffff) in (0,1) and filetype == MH_DYLIB,
                "not an ordinary ARM64 dynamic library")
        require(0 < count <= 65536 and 8*count <= bytecount <= 16*1024*1024, "unsupported Mach-O command table")
        commands = f.read(bytecount)
        require(len(commands) == bytecount, "truncated Mach-O")
    offset = 0
    build = []
    install = []
    for _ in range(count):
        require(offset + 8 <= len(commands), "invalid Mach-O command")
        cmd, size = struct.unpack_from("<II", commands, offset)
        require(size >= 8 and size % 8 == 0 and offset + size <= len(commands), "invalid Mach-O command size")
        if cmd == LC_BUILD_VERSION:
            require(size >= 24, "invalid LC_BUILD_VERSION")
            platform, minimum, sdk, tools = struct.unpack_from("<IIII", commands, offset+8)
            require(minimum > 0 and tools <= (size-24)//8, "invalid build-version fields")
            build.append((platform, minimum))
        if cmd == LC_ID_DYLIB:
            require(size >= 24, "invalid LC_ID_DYLIB")
            nameoff = struct.unpack_from("<I", commands, offset+8)[0]
            require(24 <= nameoff < size, "invalid dynamic library install name")
            text = commands[offset+nameoff:offset+size]
            require(0 in text, "unterminated dynamic library install name")
            install.append(text.split(b"\0", 1)[0].decode("utf-8"))
        offset += size
    require(offset == bytecount and len(build) == 1 and build[0][0] == 2, "not a physical iPhoneOS library")
    require(build[0][1] <= packed_version(deployment), f"MoltenVK requires iOS {version_text(build[0][1])}")
    require(install == ["@rpath/MoltenVK.framework/MoltenVK"], "wrong MoltenVK framework install name")
    return version_text(build[0][1])

def check(root, deployment):
    require(root.is_dir() and root.suffix == ".xcframework", "expected XCFramework directory")
    root=root.resolve(strict=True)
    with (root/"Info.plist").open("rb") as f:
        data = plistlib.load(f)
    choices = [x for x in data.get("AvailableLibraries", [])
               if x.get("SupportedPlatform") == "ios" and not x.get("SupportedPlatformVariant")
               and x.get("SupportedArchitectures") == ["arm64"]]
    require(len(choices) == 1, "expected one declared arm64 physical iOS slice")
    choice = choices[0]
    require(choice.get("LibraryPath") == "MoltenVK.framework", "expected dynamic MoltenVK.framework packaging")
    framework = safe_child(safe_child(root,choice["LibraryIdentifier"]),choice["LibraryPath"])
    require(framework.is_dir(), "device framework missing")
    framework=framework.resolve(strict=True)
    require(framework.is_relative_to(root), "framework escaped XCFramework")
    with (framework/"Info.plist").open("rb") as f:
        info = plistlib.load(f)
    require(info.get("CFBundleExecutable") == "MoltenVK", "unexpected framework binary")
    require(info.get("CFBundlePackageType") == "FMWK", "not a framework package")
    binary=(framework/"MoltenVK").resolve(strict=True)
    require(binary.is_relative_to(framework), "binary escaped framework")
    inspect_macho(binary,deployment)
    return framework.resolve()

if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("xcframework",type=pathlib.Path)
    parser.add_argument("--deployment",default="15.0")
    args=parser.parse_args()
    try:
        print(check(args.xcframework,args.deployment))
    except (OSError, ValueError, KeyError, TypeError, plistlib.InvalidFileException) as e:
        sys.exit(f"MoltenVK validation failed: {e}")
