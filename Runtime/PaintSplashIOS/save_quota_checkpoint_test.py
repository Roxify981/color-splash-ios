#!/usr/bin/env python3
"""Compile and exercise actual patched guest quota helper on synthetic files."""
import pathlib,sys,tempfile,subprocess
source=pathlib.Path(sys.argv[1]).read_text()
assert 'save_flush_files_locked(slot == 0xFF ? "/vol/save/common" : "/vol/save/user", true)' in source
assert 'save_flush_files_locked("/vol/save");' in source
start=source.index("static bool save_flush_files_locked(")
end=source.index("HLE(nn_save, SAVEInit)",start)
test=r'''
#include "CSNativeSaveIO.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <unordered_map>
#define PAINTSPLASH_TARGET_IOS 1
struct OpenFile { FILE* f; std::string path,mode,final_host,part; bool failed=false; };
std::unordered_map<unsigned,OpenFile> g_files;
int g_committing=0,errors=0;
void note_save_failure(const std::string&){++errors;}
'''
test+=source[start:end]
test+=r'''
std::string get(const std::string& p){std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
void put(const std::string& p,const char* s){std::ofstream out(p,std::ios::binary);out<<s;assert(out);}
int main(int argc,char** argv){
    assert(argc==2);
    std::string root=argv[1],save=root+"/save",part=save+".part1";
    put(save,"old");
    FILE* f=fopen(part.c_str(),"wb");assert(f);assert(fputs("new",f)>=0);
    g_files[1]={f,"/vol/save/user/data00.bin","wb",save,part};
    assert(save_flush_files_locked("/vol/save")); // shutdown does not prove commit
    assert(get(save)=="old"&&ftello(f)==3);
    assert(save_flush_files_locked("/vol/save/user",true)); // explicit quota durability
    assert(get(save)=="new"&&get(part)=="new"&&ftello(f)==3);
    // A new write after successful quota does not change the visible snapshot
    // until another explicit flush or close. Interruption retains last proof.
    assert(fputs("-later",f)>=0&&fflush(f)==0);
    assert(get(save)=="new"&&get(part)=="new-later");
    // Reject a conflicting writer rather than picking an arbitrary one.
    auto duplicate=save+".part2";FILE* dup=fopen(duplicate.c_str(),"wb");
    assert(dup&&fputs("other",dup)>=0);
    g_files[2]={dup,"/vol/save/user/data00.bin","wb",save,duplicate};
    assert(!save_flush_files_locked("/vol/save/user",true)&&get(save)=="new");
    assert(fclose(dup)==0&&unlink(duplicate.c_str())==0);g_files.erase(2);
    ++g_committing;assert(!save_flush_files_locked("/vol/save/user",true)&&get(save)=="new");--g_committing;
    // A different user's similarly prefixed path is not in the requested scope.
    auto other=root+"/other",otherpart=other+".part1";put(other,"other-old");
    FILE* o=fopen(otherpart.c_str(),"wb");assert(o&&fputs("other-new",o)>=0);
    g_files[3]={o,"/vol/save/user-extra/data00.bin","wb",other,otherpart};
    assert(save_flush_files_locked("/vol/save/user",true));
    assert(get(other)=="other-old"&&get(save)=="new-later");
    assert(fputs("-close",f)>=0&&cs_native_save::closeCommit(f,part,save,false));
    g_files.erase(1);assert(get(save)=="new-later-close");
    // Failure preservation: never replace an old good save with a failed temp.
    f=fopen(part.c_str(),"wb");assert(f&&fputs("failed",f)>=0);
    g_files[1]={f,"/vol/save/user/data00.bin","wb",save,part,true};
    assert(!save_flush_files_locked("/vol/save/user",true));
    assert(get(save)=="new-later-close");
    assert(!cs_native_save::closeCommit(f,part,save,true));g_files.erase(1);
    // Renamed staging path must not be accepted against a different inode.
    f=fopen(part.c_str(),"wb");assert(f&&fputs("open-old",f)>=0);
    assert(rename(part.c_str(),(part+".moved").c_str())==0);put(part,"replacement");
    assert(!cs_native_save::checkpointQuota(f,part,save,false));
    assert(get(save)=="new-later-close");assert(fclose(f)==0);
    assert(fclose(o)==0);
    for(auto& ent:std::filesystem::directory_iterator(root))assert(ent.path().string().find(".quota.")==std::string::npos);
    std::cout<<"PASS: explicit quota snapshot, shutdown unchanged, open offset unchanged, continued writes/close, duplicate/committing/failed writer refusal, scope, same-inode check and temporary cleanup\n";
}
'''
with tempfile.TemporaryDirectory() as td:
    p=pathlib.Path(td);cpp=p/"fixture.cpp";exe=p/"fixture";cpp.write_text(test)
    store=p/"storage";store.mkdir()
    subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror","-pedantic",
                    "-pthread","-I",str(pathlib.Path(__file__).parent.resolve()),str(cpp),"-o",str(exe)],check=True)
    subprocess.run([str(exe),str(store)],check=True)
