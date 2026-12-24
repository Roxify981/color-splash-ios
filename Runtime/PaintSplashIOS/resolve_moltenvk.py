#!/usr/bin/env python3
"""Select one ordinary iPhoneOS ARM64 dynamic MoltenVK framework from a local XCFramework.
Only metadata is inspected; no binary is executed or copied here.
"""
import argparse
import pathlib
import plistlib
import struct


def validate(path, deployment):
    with path.open('rb') as f:
        header=f.read(32)
        if len(header)!=32: raise ValueError('truncated framework image')
        magic,cpu,subtype,typ,ncmds,cmdbytes,_,_=struct.unpack('<8I',header)
        if magic!=0xfeedfacf or cpu!=0x0100000c or subtype&0xffffff not in (0,1) or typ!=6: raise ValueError('expected thin ARM64 dynamic iPhoneOS framework, not static or macOS/simulator image')
        if cmdbytes>16*1024*1024 or ncmds>cmdbytes//8: raise ValueError('invalid load command count')
        data=f.read(cmdbytes)
        if len(data)!=cmdbytes:raise ValueError('truncated load commands')
        off=0; platform_seen=False
        for _ in range(ncmds):
            if off+8>len(data):raise ValueError('truncated load command')
            cmd,n=struct.unpack_from('<2I',data,off)
            if n<8 or n%8 or off+n>len(data):raise ValueError('invalid load command')
            if cmd==0x32:
                if platform_seen or n<24:raise ValueError('ambiguous platform metadata')
                plat,minimum,sdk,tools=struct.unpack_from('<4I',data,off+8)
                if plat!=2 or not 0<minimum<=deployment or tools>(n-24)//8:raise ValueError('framework is not compatible iPhoneOS device slice')
                platform_seen=True
            off+=n
        if not platform_seen or off!=len(data):raise ValueError('missing platform metadata')


def device_framework(root,deployment):
    root=root.resolve(strict=True)
    with (root/'Info.plist').open('rb') as f: info=plistlib.load(f)
    candidates=[]
    for lib in info.get('AvailableLibraries',[]):
        if lib.get('SupportedPlatform')!='ios' or lib.get('SupportedPlatformVariant') or lib.get('SupportedArchitectures')!=['arm64']:continue
        folder=(root/lib['LibraryIdentifier']/lib['LibraryPath']).resolve(strict=True)
        if not folder.is_relative_to(root) or folder.name!='MoltenVK.framework':raise ValueError('unsafe or non-MoltenVK library path')
        with (folder/'Info.plist').open('rb') as f: fw=plistlib.load(f)
        exe=fw.get('CFBundleExecutable')
        if exe!='MoltenVK':raise ValueError('wrong framework executable')
        path=(folder/exe).resolve(strict=True)
        if not path.is_relative_to(folder):raise ValueError('framework executable outside slice')
        validate(path,deployment);candidates.append(folder)
    if len(candidates)!=1:raise ValueError('expected exactly one iPhoneOS arm64 dynamic MoltenVK slice')
    return candidates[0]


def version(s):
    p=s.split('.')
    if not 1<=len(p)<=3 or not all(x.isascii() and x.isdecimal() and len(x)<=5 for x in p):raise ValueError('invalid deployment')
    a,b,c=map(int,p+['0']*(3-len(p)))
    if a>65535 or b>255 or c>255:raise ValueError('invalid deployment')
    return (a<<16)|(b<<8)|c

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('xcframework',type=pathlib.Path);p.add_argument('--deployment',required=True);a=p.parse_args()
    try:print(device_framework(a.xcframework,version(a.deployment)))
    except (OSError,KeyError,ValueError,struct.error,plistlib.InvalidFileException) as e:p.exit(1,f'MoltenVK device slice check failed: {e}\n')
