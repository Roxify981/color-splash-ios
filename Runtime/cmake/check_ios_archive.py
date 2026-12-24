#!/usr/bin/env python3
"""Check device-object architecture/platform for a pre-install static archive.

Only metadata is inspected; no object code is executed, rewritten or uploaded.
This is not a replacement for linking, signing, licensing, or device tests.
"""
import argparse
import struct
from pathlib import Path


class FormatError(ValueError):
    pass


def require(ok, why):
    if not ok:
        raise FormatError(why)


def version(text):
    parts = text.split('.')
    require(1 <= len(parts) <= 3 and all(p.isascii() and p.isdecimal() and len(p) <= 5 for p in parts), 'invalid iOS deployment version')
    a, b, c = tuple(map(int, parts + ['0'] * (3-len(parts))))
    require(a <= 65535 and b <= 255 and c <= 255, 'invalid iOS deployment version')
    return a << 16 | b << 8 | c


def read_at(f, pos, n, limit):
    require(0 <= pos <= limit and 0 <= n <= limit-pos, 'truncated or out-of-range structure')
    f.seek(pos); got = f.read(n)
    require(len(got) == n, 'truncated file')
    return got


def check_object(f, start, size, deployment):
    end = start + size
    fields = struct.unpack('<8I', read_at(f,start,32,end))
    magic, cpu, subtype, filetype, ncmds, cmd_bytes, _, _ = fields
    require(magic == 0xFEEDFACF and cpu == 0x0100000C and (subtype & 0xffffff) in (0,1) and filetype == 1, 'not a standard ARM64 Mach-O object (no arm64e, dylib, fat file or LLVM bitcode)')
    require(cmd_bytes <= size-32 and ncmds <= cmd_bytes//8, 'invalid command header')
    pos, cmd_end = start+32, start+32+cmd_bytes
    seen = False
    for _ in range(ncmds):
        kind, length = struct.unpack('<2I', read_at(f,pos,8,cmd_end))
        require(length >= 8 and length % 8 == 0 and length <= cmd_end-pos, 'invalid Mach-O command length')
        if kind == 0x32:
            require(not seen and length >= 24, 'missing/duplicate/truncated platform command')
            platform, minimum, sdk, tools = struct.unpack('<4I',read_at(f,pos+8,16,cmd_end))
            require(tools <= (length-24)//8, 'truncated build-tool metadata')
            require(platform == 2, 'not iPhoneOS device object (macOS/simulator are not installable)')
            require(0 < minimum <= deployment, 'object deployment minimum is newer than target or absent')
            seen = True
        pos += length
    require(seen and pos == cmd_end, 'missing LC_BUILD_VERSION or mismatched command sizes')


def check_archive(path, deployment):
    objects = 0
    metadata = {b'/', b'//', b'/SYM64/', b'__.SYMDEF', b'__.SYMDEF SORTED', b'__.SYMDEF_64', b'__.SYMDEF_64 SORTED'}
    with path.open('rb') as f:
        f.seek(0,2); end = f.tell()
        require(read_at(f,0,8,end) == b'!<arch>\n', 'expected ordinary non-thin static archive')
        pos=8
        while pos < end:
            header=read_at(f,pos,60,end)
            require(header[58:] == b'`\n', 'invalid archive member header')
            raw=header[48:58].strip(); require(raw.isdigit(),'invalid archive member length')
            size=int(raw); body=pos+60; require(size<=end-body,'truncated archive member')
            payload, payload_size=body,size
            name=header[:16].rstrip()
            if name.startswith(b'#1/'):
                n=name[3:]; require(n.isdigit() and int(n)<=size and int(n)<=65536,'invalid BSD member name')
                n=int(n); name=read_at(f,body,n,end).rstrip(b'\x00'); payload+=n; payload_size-=n
            if name not in metadata and name.rstrip(b'/') not in metadata:
                check_object(f,payload,payload_size,deployment); objects+=1
            pos=body+size
            if size % 2:
                require(read_at(f,pos,1,end) == b'\n', 'invalid archive padding'); pos+=1
        require(objects>0, 'static archive contains no device objects')
    return objects


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive',type=Path); parser.add_argument('--deployment',required=True)
    args=parser.parse_args()
    try:
        count=check_archive(args.archive, version(args.deployment))
    except (OSError, FormatError, struct.error) as exc:
        parser.exit(1, f'Archive check failed: {exc}\n')
    print(f'Verified {count} ordinary ARM64 iPhoneOS object member(s); actual linkage and signing remain required.')

if __name__ == '__main__': main()
