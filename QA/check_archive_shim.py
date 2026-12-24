#!/usr/bin/env python3
"""Run the project's C importer against original ZIP / stored RAR4 / 7z files (host only)."""
from pathlib import Path
import ctypes as C
import shutil
import subprocess
import tempfile
import sys
from make_mod_containers import run, texture, NEST

def check(library):
    lib=C.CDLL(str(Path(library).resolve()))
    P=C.c_void_p
    for fn,restype,args in [
        ("cs_archive_open",P,[C.c_char_p,C.c_int]),
        ("cs_archive_next",C.c_int,[P,C.POINTER(C.c_char_p),C.POINTER(C.c_uint64),C.POINTER(C.c_int)]),
        ("cs_archive_read",C.c_int64,[P,P,C.c_size_t]),
        ("cs_archive_close",None,[P])]:
        f=getattr(lib,fn);f.restype=restype;f.argtypes=args
    def decode(file,kind):
        reader=lib.cs_archive_open(bytes(file),kind)
        if not reader:raise ValueError("open rejected")
        try:
            name=C.c_char_p();size=C.c_uint64();folder=C.c_int()
            if lib.cs_archive_next(reader,C.byref(name),C.byref(size),C.byref(folder))!=1:
                raise ValueError("header rejected")
            if folder.value or not name.value:raise ValueError("expected regular file")
            result=[];buf=C.create_string_buffer(11)
            while True:
                n=lib.cs_archive_read(reader,buf,len(buf))
                if n<0:raise ValueError("data rejected")
                if not n:break
                result.append(buf.raw[:n])
            payload=b"".join(result);first=name.value.decode()
            if size.value!=len(payload):raise ValueError("size incorrect")
            if lib.cs_archive_next(reader,C.byref(name),C.byref(size),C.byref(folder))!=0:
                raise ValueError("archive did not end cleanly")
            return first,payload
        finally:
            lib.cs_archive_close(reader)
    def rejects(file,kind):
        try:decode(file,kind)
        except ValueError:return
        raise AssertionError("unexpected acceptance: "+file.name)
    with tempfile.TemporaryDirectory() as temp:
        root=Path(temp); fixtures=root/"fixtures";run(fixtures)
        for kind,ext in enumerate(("zip","rar","7z"),1):
            file=fixtures/("demo."+ext)
            assert decode(file,kind)==(NEST,texture())
            rejects(file,1 if kind!=1 else 3)
            broken=root/("truncated."+ext);broken.write_bytes(file.read_bytes()[:11]);rejects(broken,kind)
        if shutil.which("zip"):
            f=root/"fixture.txt";f.write_bytes(b"just a synthetic fixture")
            protected=root/"protected.zip"
            subprocess.run(["zip","-q","-P","fixture-only",protected.name,f.name],cwd=root,check=True)
            rejects(protected,1)  # never supply any password or try to decrypt
            print("Rejected locally made password-protected ZIP without requesting or using a password.")
        print("C importer returned exact nested path and bytes across ZIP/RAR4/7z; wrong container and truncated fixtures rejected.")
if __name__=="__main__":
    if len(sys.argv)!=2:sys.exit("usage: python3 check_archive_shim.py /path/to/compiled/CSArchiveShim.so")
    check(sys.argv[1])
