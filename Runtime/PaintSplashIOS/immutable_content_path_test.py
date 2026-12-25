#!/usr/bin/env python3
"""Exercise actual patched host resolver with synthetic local mounts and counted stat calls."""
import pathlib
import subprocess
import sys
import tempfile

source=pathlib.Path(sys.argv[1]).read_text()
start=source.index("std::string host_path_exact(const std::string& guest);")
end=source.index("// 0777 under the umask",start)
resolver=source[start:end]
test=r'''
#include <cassert>
#include <cstring>
#include <dirent.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <strings.h>
#include <sys/stat.h>
#include "CSImmutableContentPathCache.hpp"
namespace config { std::string game_dir, save_dir; }
namespace packs {
    std::string fileOverride, dirOverride;
    std::string content_file(const std::string&) { return fileOverride; }
    std::string content_dir(const std::string&) { return dirOverride; }
}
static unsigned stats=0;
static int countedStat(const char* p, struct stat* s) { ++stats; return ::stat(p,s); }
#define stat(...) countedStat(__VA_ARGS__)
#define PAINTSPLASH_TARGET_IOS 1
'''
test+=resolver+r'''
#undef stat
int main(int argc,char**argv) {
    assert(argc==2);
    const std::string root=argv[1]; config::game_dir=root+"/sealed";config::save_dir=root+"/save";
    std::filesystem::create_directories(config::game_dir+"/content/Folder");
    std::filesystem::create_directories(config::save_dir);
    const std::string original=config::game_dir+"/content/Folder/Asset.bin";
    std::ofstream(original)<<"base";
    std::ofstream(config::save_dir+"/Use.bin")<<"save";
    const auto guest="/vol/content/folder/asset.bin";
    assert(host_path(guest)==original);
    stats=0;
    for(int i=0;i<10000;++i)assert(host_path(guest)==original);
    assert(stats==0);
    const std::string mod=root+"/overlay.bin";
    std::ofstream(mod)<<"mod";
    packs::fileOverride=mod;
    assert(host_path(guest)==mod);  // mod always wins over warm base cache
    packs::fileOverride.clear();
    assert(host_path(guest)==original);
    auto missing="/vol/content/missing";
    packs::dirOverride=root+"/mod-directory";
    assert(host_path(missing)==packs::dirOverride);
    packs::dirOverride.clear();
    assert(host_path(missing)==config::game_dir+"/content/missing");
    stats=0;
    assert(host_path("/vol/save/Use.bin")==config::save_dir+"/Use.bin");
    cs_immutable_content::PathCache cache(1);
    cache.remember("a","b");cache.remember("c","d");
    assert(cache.size()==1&&cache.find("a")=="b"&&cache.find("c").empty());
    assert(host_path(guest)==original);
    std::ifstream data(host_path(guest)); std::string read;data>>read;assert(read=="base");
    std::cout<<"PASS: 10,000 warm content lookups generated zero resolver stat calls; mod precedence, misses, save paths and bytes preserved\n";
}
'''
with tempfile.TemporaryDirectory() as tmp:
    d=pathlib.Path(tmp);cpp=d/"resolver.cpp";exe=d/"resolver"
    cpp.write_text(test)
    subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror","-pedantic","-pthread",
                    "-I",str(pathlib.Path(__file__).parent.resolve()),str(cpp),"-o",str(exe)],check=True)
    subprocess.run([str(exe),str(d)],check=True)
