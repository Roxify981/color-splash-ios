#pragma once
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>
namespace fs=std::filesystem;
using Bytes=std::vector<uint8_t>;
void put(Bytes& b,size_t p,uint32_t x){for(int i=0;i<4;++i)b[p+i]=uint8_t(x>>(24-8*i));}
void put16(Bytes& b,size_t p,uint16_t x){b[p]=x>>8;b[p+1]=uint8_t(x);}
Bytes nativeGraphics(char name='A',uint8_t pixel=1){
    // Original minimal synthetic FRES metadata, not a game asset.
    Bytes b(0xa0,0);put(b,0,0x46524553);put(b,4,0x03050003);put16(b,8,0xfeff);put16(b,10,16);
    put(b,0xc,b.size());put(b,0x10,4);
    put(b,0x14,0x9c-0x14);put(b,0x18,8);put(b,0x1c,0x98-0x1c);
    put(b,0x20,0x70-0x20);put16(b,0x50,1);
    put(b,0x6c,0x46544558);put(b,0x70,40);put(b,0x74,1);
    put16(b,0x7c,1); // root child
    put16(b,0x8c,0);put16(b,0x8e,1);
    put(b,0x90,0x9c-0x90);put(b,0x94,uint32_t(int32_t(0x6c-0x94)));
    put(b,0x98,1);b[0x9c]=name;
    // Keep metadata fixed, alter just an otherwise unused synthetic byte.
    b[0x68]=pixel;
    Bytes raw(16,0);uint32_t n=uint32_t(b.size());
    for(unsigned j=0;j<4;++j){raw[j]=uint8_t(n>>(8*j));raw[j+4]=raw[j];}
    raw[8]=0x13;raw[12]=0x11;for(unsigned j=0;j<3;++j){raw[9+j]=uint8_t(n>>(8*j));raw[13+j]=raw[9+j];}
    for(size_t p=0;p<b.size();p+=8){raw.push_back(0);const auto end=std::min(b.size(),p+8);raw.insert(raw.end(),b.begin()+p,b.begin()+end);}
    return raw;
}
void write(const fs::path& p,const Bytes& v){fs::create_directories(p.parent_path());std::ofstream o(p,std::ios::binary);o.write(reinterpret_cast<const char*>(v.data()),v.size());assert(o);}
