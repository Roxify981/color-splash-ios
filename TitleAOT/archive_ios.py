#!/usr/bin/env python3
"""Mac/Xcode build-host step only. Linker input archive; not a signed app/IPA."""
import argparse,os,pathlib,subprocess,sys,tempfile
from make_table import run,check,macho_symbols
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
        members=subprocess.check_output(["xcrun","--sdk","iphoneos","ar","-t",str(result)],text=True).splitlines()
        check(sorted(members)==sorted(pathlib.Path(p).name for p in paths),"archive members differ from analyzed plan")
        # Exclusive publish, never overwrite an existing private output.
        os.link(result,output)
    print(f"Created private iPhoneOS static archive with {len(paths)} native object members.")
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("manifest",type=pathlib.Path);p.add_argument("repo",type=pathlib.Path);p.add_argument("output",type=pathlib.Path);a=p.parse_args()
    try:main(a.manifest.resolve(),a.repo.resolve(),a.output.absolute())
    except (OSError,ValueError,subprocess.CalledProcessError) as e:sys.exit(str(e))
