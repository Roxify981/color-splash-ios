#include "CSIOSModCompatibility.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstdint>
#include "ios_compatibility_fixture.hpp"
int main(){
    auto root=fs::temp_directory_path()/("cs-compat-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} clean{root};
    const auto base=root/"Game/content",packs=root/"private/ContentPacks",stage=packs/".stage-12345678-1234-1234-1234-1234567890ab"/"content";
    const auto rel=fs::path("Graphics/Test.bfres.lz"),replacement=stage/"graphics/test.BFRES.LZ";
    write(base/rel,nativeGraphics());write(replacement,nativeGraphics('A',2));
    const auto title="000500001f600a00";
    assert(!cs_ios_bind_content_compatibility(base.c_str(),packs.c_str(),title,17));
    assert(cs_ios_bind_content_compatibility(base.c_str(),packs.c_str(),title,16));
    assert(!cs_ios_bind_content_compatibility(base.c_str(),packs.c_str(),title,16));
    auto check=[&](unsigned expect){char reason[10];unsigned status=cs_ios_assess_content_pack(stage.c_str(),title,16,reason,sizeof reason);if(status!=expect)std::cerr<<"Unexpected status "<<status<<" ("<<reason<<")\n";assert(status==expect&&reason[9]==0);};
    check(CS_IOS_MOD_COMPATIBLE);
    write(replacement,nativeGraphics('B'));check(CS_IOS_MOD_AMBIGUOUS);
    auto corrupt=nativeGraphics();corrupt[18]=0;corrupt[17]=0;write(replacement,corrupt);check(CS_IOS_MOD_INCOMPATIBLE);
    write(replacement,nativeGraphics());write(stage/"other.png",{1,2,3});check(CS_IOS_MOD_AMBIGUOUS);fs::remove(stage/"other.png");
    write(stage/"file.rpx",{1,2,3});check(CS_IOS_MOD_INCOMPATIBLE);fs::remove(stage/"file.rpx");
    fs::create_symlink(base/rel,stage/"symlink.bfres.lz");check(CS_IOS_MOD_INCOMPATIBLE);fs::remove(stage/"symlink.bfres.lz");
    assert(cs_ios_assess_content_pack(stage.c_str(),title,0,nullptr,0)==CS_IOS_MOD_INCOMPATIBLE);
    assert(cs_ios_assess_content_pack(base.c_str(),title,16,nullptr,0)==CS_IOS_MOD_INCOMPATIBLE);
    auto outside=root/"elsewhere"/".stage-12345678-1234-1234-1234-1234567890ab"/"content";
    write(outside/rel,nativeGraphics());assert(cs_ios_assess_content_pack(outside.c_str(),title,16,nullptr,0)==CS_IOS_MOD_INCOMPATIBLE);
    std::cout<<"native structural data-only compatibility fixtures passed\n";
}
