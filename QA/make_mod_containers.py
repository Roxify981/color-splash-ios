#!/usr/bin/env python3
"""Offline synthetic, unencrypted archiver fixtures. Never reads any user mod or game file."""
import argparse
import ctypes as C
import ctypes.util
from pathlib import Path
import stat
import struct
import zlib
import zipfile

# RAR 1.5–4.x documented store method, summarized in the RAR publisher's technote:
# https://sources.debian.org/src/rar/2%3A4.0.b3-1/technote.txt/
# No RAR compressor included; this exercises the actual store-format header/CRC reader.
NEST = "Arbitrary Folder/Extras/BluePack/content/Textures/Test.png"
def texture():
    """Original valid 2x1 RGBA test texture (red, blue); no title assets."""
    def chunk(tag,data):
        return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data))
    return b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",2,1,8,6,0,0,0))+chunk(b"IDAT",zlib.compress(bytes([0,255,0,0,255,0,0,255,255])))+chunk(b"IEND",b"")

def stored_rar(path, payload):
    fname=NEST.encode()
    def head(kind,flags,body):
        h=struct.pack("<BHH",kind,flags,7+len(body))+body
        return struct.pack("<H",zlib.crc32(h)&0xffff)+h
    main=head(0x73,0,b"\0"*6)
    file=head(0x74,0x8000,struct.pack("<IIBIIBBHI",len(payload),len(payload),3,zlib.crc32(payload),0,20,0x30,len(fname),0o100644)+fname)
    path.write_bytes(b"Rar!\x1a\x07\0"+main+file+payload+head(0x7b,0,b""))

class Archive:
    """Use the installed libarchive; no download/install or protected samples."""
    def __init__(self):
        name=ctypes.util.find_library("archive")
        if not name: raise RuntimeError("optional host libarchive is not installed")
        self.lib=C.CDLL(name)
        ptr, n, i, sz, string = C.c_void_p, C.c_ssize_t, C.c_int, C.c_size_t, C.c_char_p
        specs={
           "archive_write_new":(ptr,), "archive_write_set_format_7zip":(i,ptr),
           "archive_write_open_filename":(i,ptr,string),"archive_entry_new":(ptr,),
           "archive_entry_set_pathname":(None,ptr,string),"archive_entry_set_size":(None,ptr,C.c_int64),
           "archive_entry_set_filetype":(None,ptr,C.c_uint),"archive_entry_set_perm":(None,ptr,C.c_uint),
           "archive_write_header":(i,ptr,ptr),"archive_write_data":(n,ptr,ptr,sz),
           "archive_entry_free":(None,ptr),"archive_write_close":(i,ptr),"archive_write_free":(i,ptr),
           "archive_read_new":(ptr,),"archive_read_support_filter_all":(i,ptr),
           "archive_read_support_format_all":(i,ptr),"archive_read_open_filename":(i,ptr,string,sz),
           "archive_read_next_header":(i,ptr,C.POINTER(ptr)),"archive_entry_pathname":(string,ptr),
           "archive_read_data":(n,ptr,ptr,sz),"archive_read_free":(i,ptr),
           "archive_format_name":(string,ptr),"archive_error_string":(string,ptr)}
        for k,(r,*a) in specs.items():
            f=getattr(self.lib,k);f.restype=r;f.argtypes=a
    def good(self,a,rc):
        if rc<0: raise RuntimeError((self.lib.archive_error_string(a) or b"archive operation failed").decode(errors="replace"))
    def seven(self,path,payload):
        l=self.lib;a=l.archive_write_new();entry=l.archive_entry_new()
        try:
            self.good(a,l.archive_write_set_format_7zip(a));self.good(a,l.archive_write_open_filename(a,bytes(path)))
            l.archive_entry_set_pathname(entry,NEST.encode());l.archive_entry_set_size(entry,len(payload))
            l.archive_entry_set_filetype(entry,stat.S_IFREG);l.archive_entry_set_perm(entry,0o644)
            self.good(a,l.archive_write_header(a,entry))
            count=l.archive_write_data(a,C.c_char_p(payload),len(payload));self.good(a,count)
            if count!=len(payload):raise RuntimeError("short write")
            self.good(a,l.archive_write_close(a))
        finally:
            l.archive_entry_free(entry);l.archive_write_free(a)
    def verify(self,path,expected):
        l=self.lib;a=l.archive_read_new()
        try:
            l.archive_read_support_filter_all(a);l.archive_read_support_format_all(a)
            self.good(a,l.archive_read_open_filename(a,bytes(path),16384));entry=C.c_void_p()
            self.good(a,l.archive_read_next_header(a,C.byref(entry)))
            if (l.archive_entry_pathname(entry) or b"").decode()!=NEST:raise ValueError("wrong archived name")
            found=[];buf=C.create_string_buffer(4096)
            while True:
                count=l.archive_read_data(a,buf,len(buf));self.good(a,count)
                if not count:break
                found.append(buf.raw[:count])
            if b"".join(found)!=expected:raise ValueError("wrong extracted file")
            label=(l.archive_format_name(a) or b"?").decode()
            if l.archive_read_next_header(a,C.byref(entry))!=1:raise ValueError("expected EOF immediately after fixture")
            return label
        finally:l.archive_read_free(a)

def run(folder):
    folder.mkdir(mode=0o700,parents=False,exist_ok=False)
    data=texture()
    with zipfile.ZipFile(folder/"demo.zip","x",zipfile.ZIP_DEFLATED) as z:z.writestr(NEST,data)
    stored_rar(folder/"demo.rar",data)
    ar=Archive();ar.seven(folder/"demo.7z",data)
    for file in sorted(folder.iterdir()):
        print(f"Verified {file.name} ({ar.verify(file,data)}): nested path + {len(data)} exact decoded bytes.")
    print("Fixture codecs only: not proof of iOS library availability, game texture compatibility, all RAR/7z variants, or title UI.")
if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("new_output_directory",type=Path);a=ap.parse_args()
    run(a.new_output_directory)
