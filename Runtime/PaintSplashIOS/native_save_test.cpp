#include "CSNativeSaveIO.hpp"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
namespace fs=std::filesystem;
void put(const fs::path& p,const std::string& s){std::ofstream out(p,std::ios::binary);out<<s;assert(out);}
std::string get(const fs::path& p){std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
int main(){
    const auto root=fs::temp_directory_path()/("cs-native-save-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(root));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
    const auto save=root/"ordinary-save",p1=root/"ordinary-save.part1",p2=root/"ordinary-save.part2",p3=root/"ordinary-save.part3",other=root/"unrelated";
    put(save,"synthetic last complete record");
    FILE* staged=std::fopen(p1.c_str(),"wb");assert(staged);
    assert(std::fputs("synthetic new complete record",staged)>=0);
    assert(cs_native_save::flushDurable(staged));
    // A plain stream flush is not the explicit guest quota checkpoint.
    assert(get(save)=="synthetic last complete record");
    assert(cs_native_save::checkpointQuota(staged,p1.string(),save.string(),false));
    assert(get(save)=="synthetic new complete record"&&fs::exists(p1));
    assert(cs_native_save::closeCommit(staged,p1.string(),save.string(),false));
    assert(!fs::exists(p1)&&get(save)=="synthetic new complete record");
    // A failed native write, even if some temporary bytes are present, does
    // not replace the last complete record.
    staged=std::fopen(p2.c_str(),"wb");assert(staged);assert(std::fputs("incomplete",staged)>=0);
    assert(!cs_native_save::closeCommit(staged,p2.string(),save.string(),true));
    assert(!fs::exists(p2)&&get(save)=="synthetic new complete record");
    // Simulate an interruption before guest FSCloseFile. Only a leftover
    // transaction remains; cold-open still sees the prior committed save.
    put(p3,"synthetic interrupted bytes");
    assert(get(save)=="synthetic new complete record"&&fs::exists(p3));
    fs::remove(p3);assert(get(save)=="synthetic new complete record");
    put(other,"not a transaction for this save");
    staged=std::fopen(other.c_str(),"rb");assert(staged);
    assert(!cs_native_save::closeCommit(staged,other.string(),save.string(),false));
    assert(fs::exists(other)&&get(other)=="not a transaction for this save");
    assert(cs_native_save::closeFile(std::fopen(other.c_str(),"rb"),false,false));
    assert(!cs_native_save::closeFile(nullptr,true,false));
    std::cout<<"native save flush/commit/interruption/reopen fixtures passed\n";
}
