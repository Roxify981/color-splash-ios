#!/usr/bin/env python3
"""Requires already available pinned public source declarations; no title material."""
import argparse,hashlib,pathlib,shutil,subprocess,sys,tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from make_table import parse,validate_objects,macho_symbols
PINS={
"runtime/src/recomp/program.h":"75c09b79b73f0dade9f56d2fd0ff2bb3e3a1ba37a3cb3e98a24cb9067d088a12",
"runtime/src/recomp/emit.h":"1d4a3a570396d06bb73181e46358f53767ed141d224f3b4495bf4d7c4525030a",
"runtime/src/recomp/loader.h":"baea178b499181dcc48370c34d28e56a45360c17675a7b1765c46a9a680801dc",
"runtime/src/sha256.h":"94b0b28fea6187bf59f8d56edff4801a7f34e291b99d99e3c658d82da2322969",
"runtime/src/sha256.cpp":"0bd9440a522c232aee615cd18fa2699765e8b41fce39006a0f4ed3d5d6738302",
"runtime/src/release.h":"fd2a99c8c974f9a39adfb50fa2811ab55b696d81a0811a3e895893d77ee43843",
"runtime/src/gameid.h":"960ef47fade57707d8581553d27322f73c0da72bcbc2827f42ab81fe85a48258",
"runtime/include/recomp_table.h":"39e45c7689e02b127b18c8c5da312a9a08ec1101673f2b663d40d9d99a8a41e8",
}
def cmd(*args):
    subprocess.run([str(a) for a in args],check=True)
def reject(f):
    try:f()
    except ValueError:return
    raise AssertionError("malformed input was accepted")
def run(repo,smoke):
    with tempfile.TemporaryDirectory(prefix="cs-synthetic-aot-") as d:
        tmp=pathlib.Path(d)
        for path,sha in PINS.items():
            source=repo/path;data=source.read_bytes()
            if hashlib.sha256(data).hexdigest()!=sha:raise ValueError("public fixture hash mismatch: "+path)
            target=tmp/path;target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(data)
        r=tmp/"runtime/src/recomp";inc=tmp/"runtime/include"
        for p in (ROOT/"payload").iterdir():shutil.copyfile(p,r/p.name)
        (r/"target.h").write_text('#pragma once\nnamespace recomp{constexpr const char* kTargetTriple="arm64-apple-ios15.0";}\n')
        (inc/"ppc.h").write_text("#pragma once\n#include <stdint.h>\nstruct Cpu{uint32_t value;};typedef void(*PpcFunc)(Cpu*);\n")
        out=tmp/"out";out.mkdir();t=tmp/"table";t.mkdir()
        cmd(sys.executable,ROOT/"tests/generate_synthetic_objects.py",smoke,out)
        opts=["g++","-std=c++17","-Wall","-Wextra","-Werror","-pedantic","-I"+str(r)]
        sha=tmp/"runtime/src/sha256.cpp"
        cmd(*opts,ROOT/"tests/manifest_probe.cpp",sha,"-o",tmp/"manifest")
        cmd(tmp/"manifest",out,(out/"object_name.txt").read_text())
        manifest=out/"cs-aot-manifest.txt"
        cmd(sys.executable,ROOT/"make_table.py",manifest,t)
        cmd(*opts,"-I"+str(inc),ROOT/"tests/loader_probe.cpp",sha,r/"cs_ios_static_loader.cpp",t/"cs_static_table.cpp",out/"synthetic.host.o","-o",tmp/"loader")
        cmd(tmp/"loader",out/"trusted-test-patch")
        text=manifest.read_text()
        for bad in (text.replace("arm64-apple-ios15.0","arm64-apple-macosx15.0"),
                    text.replace("function 00001000","function 00002000"),
                    text.replace("f_00009000","f_BAD"),text.replace("object m_","object ../m_")):
            reject(lambda:parse(bad))
        p=parse(text);obj=out/p[3][0];raw=obj.read_bytes()
        reject(lambda:macho_symbols(raw[:31]))
        # Mutate device build version command into simulator metadata.
        import struct
        bad=bytearray(raw);pos=32
        for _ in range(struct.unpack_from("<I",bad,16)[0]):
            typ,n=struct.unpack_from("<2I",bad,pos)
            if typ==0x32:struct.pack_into("<I",bad,pos+8,7);break
            pos+=n
        reject(lambda:macho_symbols(bad))
        obj.write_bytes(raw+b"x")
        reject(lambda:validate_objects(out,p))
        print("PASS: malformed manifests, unsafe paths, duplicate entries, simulator/truncated/corrupted objects rejected")
if __name__=="__main__":
    a=argparse.ArgumentParser();a.add_argument("pinned_public_checkout",type=pathlib.Path);a.add_argument("original_smoke_helper",type=pathlib.Path);v=a.parse_args()
    run(v.pinned_public_checkout.resolve(),v.original_smoke_helper.resolve())
