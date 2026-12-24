#!/usr/bin/env python3
"""Mac/Xcode build-host step only. Linker input archive; not a signed app/IPA."""
import argparse,os,pathlib,subprocess,sys,tempfile
from make_table import run,check,macho_symbols

_DARWIN_INDEX={b"__.SYMDEF",b"__.SYMDEF SORTED",b"__.SYMDEF_64",b"__.SYMDEF_64 SORTED"}

def verify_archive_members(archive, paths):
    """Exact ordinary Darwin object membership independent of ar -t display.

    Apple libtool writes a ranlib index (which some ar versions print), BSD
    #1/ extended names padded with NUL, and may round object size to eight
    bytes with newline fill. Validate every expected object's original bytes,
    permitting only that exact alignment fill. Never ignore unknown members.
    """
    expected={}
    for path in map(pathlib.Path, paths):
        name=path.name.encode("ascii")
        check(name not in expected and name not in _DARWIN_INDEX and path.is_file() and not path.is_symlink(),"invalid/duplicate expected archive member")
        check(0<path.stat().st_size<=512<<20,"invalid expected object size")
        expected[name]=path
    check(bool(expected),"no expected device objects")
    seen=set();indexes=0
    with archive.open("rb") as f:
        end=archive.stat().st_size
        check(f.read(8)==b"!<arch>\n","expected ordinary non-thin Darwin archive")
        while f.tell()<end:
            header=f.read(60)
            check(len(header)==60 and header[-2:]==b"`\n","invalid archive member header")
            size=header[48:58].strip()
            check(size.isdigit(),"invalid archive member size")
            size=int(size);body=f.tell()
            check(size<=end-body and size<=512<<20,"truncated/oversize archive member")
            name=header[:16].rstrip(b" ");payload_size=size
            if name.startswith(b"#1/"):
                raw=name[3:]
                check(raw.isdigit() and 0<int(raw)<=min(size,65536),"invalid Darwin extended member name")
                n=int(raw);name_bytes=f.read(n)
                check(len(name_bytes)==n,"truncated extended member name")
                name=name_bytes.rstrip(b"\x00")
                check(name and b"\x00" not in name,"invalid extended member name")
                payload_size-=n
            elif name.endswith(b"/"):
                name=name[:-1]
            if name in _DARWIN_INDEX:
                check(not seen and indexes==0 and payload_size>=8,"missing/misplaced/duplicate Darwin symbol index")
                indexes+=1;f.seek(body+size)
            else:
                check(indexes==1 and name in expected and name not in seen,"unexpected/duplicate archive object member")
                original=expected[name].read_bytes()
                pad=(-len(original))%8
                check(payload_size in (len(original),len(original)+pad),"archive member size differs from original object")
                check(f.read(len(original))==original,"archive member bytes differ from original object")
                extra=payload_size-len(original)
                check(f.read(extra)==b"\n"*extra,"invalid Darwin object alignment fill")
                # Strict platform and object-symbol checks apply independently
                # to each byte-identical member, including the generated table.
                macho_symbols(original)
                seen.add(name)
            check(f.tell()==body+size,"archive member boundary mismatch")
            if size%2:check(f.read(1)==b"\n","invalid archive member padding")
        check(f.tell()==end and indexes==1 and seen==set(expected),"archive members differ from analyzed plan")
    return len(seen)
def main(manifest,repo,output):
    check(output.suffix==".a" and not output.exists() and output.parent.is_dir(),"provide fresh private .a path")
    check(repo.is_dir() and (repo/"runtime/include/recomp_table.h").is_file(),"missing patched runtime checkout")
    # These paths are consumed by libtool -filelist.
    for p in (manifest,repo,output):
        check("\n" not in str(p) and "\r" not in str(p),"unsupported newline in path")
    os.umask(0o077)
    with tempfile.TemporaryDirectory(prefix="cs-private-aot-",dir=output.parent) as folder:
        temp=pathlib.Path(folder);run(manifest,temp)
        sdk=subprocess.check_output(["xcrun","--sdk","iphoneos","--show-sdk-path"],text=True).strip()
        table=temp/"cs_static_table.o"
        subprocess.run(["xcrun","--sdk","iphoneos","clang++","-target","arm64-apple-ios15.0",
                        "-isysroot",sdk,"-std=c++17","-DPAINTSPLASH_TARGET_IOS=1","-I"+str(repo/"runtime/include"),
                        "-c",str(temp/"cs_static_table.cpp"),"-o",str(table)],check=True)
        defs,_=macho_symbols(table.read_bytes())
        needed=["_g_recomp_funcs","_g_recomp_func_count","_g_recomp_imports","_g_recomp_import_count",
                "_g_recomp_entry_point","_cs_aot_rpx_sha256","_cs_aot_builtin_patch_sha256"]
        check(all(defs.count(sym)==1 for sym in needed),"compiled table symbols missing or duplicated")
        paths=(temp/"objects.txt").read_text().splitlines()
        paths.append(str(table))
        files=temp/"linkfiles.txt";files.write_text("\n".join(paths)+"\n")
        result=temp/"private.a"
        subprocess.run(["xcrun","--sdk","iphoneos","libtool","-static","-filelist",str(files),"-o",str(result)],check=True)
        verify_archive_members(result,paths)
        # Exclusive publish, never overwrite an existing private output.
        os.link(result,output)
    print(f"Created private iPhoneOS static archive with {len(paths)} native object members.")
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("manifest",type=pathlib.Path);p.add_argument("repo",type=pathlib.Path);p.add_argument("output",type=pathlib.Path);a=p.parse_args()
    try:main(a.manifest.resolve(),a.repo.resolve(),a.output.absolute())
    except (OSError,ValueError,subprocess.CalledProcessError) as e:sys.exit(str(e))
