// Original iOS AOT integration; matches the public Paint Splash CodePatch structure.
#pragma once
#include "program.h"
#include "../sha256.h"
#include <cstdint>
#include <algorithm>
#include <utility>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>
namespace recomp {
constexpr size_t cs_aot_patchLimit=16u<<20;
inline void cs_aot_put32(std::vector<uint8_t>& out,uint32_t n) {
    for(unsigned k=0;k<4;++k) out.push_back(uint8_t(n>>(8*k)));
}
inline bool cs_aot_encode_patch(const CodePatch* p,std::vector<uint8_t>& out,std::string& err) {
    out={'C','S','A','O','T','P','0','1'};
    const CodePatch empty{};
    if(!p)p=&empty;
    if(p->writes.size()>100000 || p->entries.size()>100000 ||
        p->caveHi<p->caveLo || uint64_t(p->caveHi)-p->caveLo>(4u<<20)) {
        err="invalid built-in patch size";return false;
    }
    cs_aot_put32(out,p->caveLo); cs_aot_put32(out,p->caveHi);
    cs_aot_put32(out,(uint32_t)p->writes.size()); cs_aot_put32(out,(uint32_t)p->entries.size());
    for(const auto& w:p->writes) {
        if(w.bytes.empty() || w.bytes.size()>cs_aot_patchLimit || uint64_t(w.addr)+w.bytes.size()>0x100000000ULL ||
           out.size()+8+w.bytes.size()>cs_aot_patchLimit) { err="invalid built-in write";return false; }
        cs_aot_put32(out,w.addr);cs_aot_put32(out,(uint32_t)w.bytes.size());
        out.insert(out.end(),w.bytes.begin(),w.bytes.end());
    }
    if(out.size()+p->entries.size()*4>cs_aot_patchLimit){err="too many built-in entries";return false;}
    for(uint32_t a:p->entries)cs_aot_put32(out,a);
    return true;
}
inline std::string cs_aot_hex(const void* v,size_t n) {
    const auto* p=static_cast<const uint8_t*>(v);
    static constexpr char h[]="0123456789abcdef";
    std::string out;out.reserve(n*2);
    for(size_t k=0;k<n;++k){out.push_back(h[p[k]>>4]);out.push_back(h[p[k]&15]);}
    return out;
}
inline std::string cs_aot_bytes_digest(const std::vector<uint8_t>& bytes) {
    shasum::Sha256 s;s.update(bytes.data(),bytes.size());
    uint8_t digest[32];s.final(digest);return cs_aot_hex(digest,32);
}
inline bool cs_aot_patch_digest(const CodePatch* p,std::string& digest,std::string& err) {
    std::vector<uint8_t> bytes;
    if(!cs_aot_encode_patch(p,bytes,err))return false;
    digest=cs_aot_bytes_digest(bytes);return true;
}
inline bool cs_aot_write_patch(const CodePatch* p,const std::string& path,std::string& err) {
    std::vector<uint8_t> bytes;
    if(!cs_aot_encode_patch(p,bytes,err))return false;
    const std::string tmp=path+".tmp";
    std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()),(std::streamsize)bytes.size());f.close();
    if(!f || std::rename(tmp.c_str(),path.c_str())){err="cannot publish patch snapshot";return false;}
    return true;
}
inline bool cs_aot_read_patch(const std::string& path,CodePatch& out,std::string& err) {
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f || f.tellg()<24 || uint64_t(f.tellg())>cs_aot_patchLimit){err="invalid patch snapshot file size";return false;}
    const size_t size=(size_t)f.tellg(); f.seekg(0);
    std::vector<uint8_t> bytes(size);
    f.read(reinterpret_cast<char*>(bytes.data()),(std::streamsize)size);
    const std::vector<uint8_t> magic{'C','S','A','O','T','P','0','1'};
    if(!f || !std::equal(magic.begin(),magic.end(),bytes.begin())){err="bad patch snapshot";return false;}
    size_t i=8; bool valid=true;
    auto take=[&](){uint32_t n=0;if(i+4>size){valid=false;return n;}
        for(unsigned k=0;k<4;++k) n|=uint32_t(bytes[i++])<<(8*k);
        return n;};
    CodePatch p;
    p.caveLo=take();p.caveHi=take();const uint32_t w=take(),e=take();
    if(!valid || w>100000 || e>100000 || p.caveHi<p.caveLo ||
        uint64_t(p.caveHi)-p.caveLo>(4u<<20)){err="bad patch snapshot header";return false;}
    for(uint32_t k=0;k<w;++k) {
        const uint32_t addr=take(),n=take();
        if(!valid || !n || n>size-i || uint64_t(addr)+n>0x100000000ULL){err="bad patch snapshot write";return false;}
        p.writes.push_back({addr,{bytes.begin()+i,bytes.begin()+i+n}});i+=n;
    }
    for(uint32_t k=0;k<e;++k) {p.entries.push_back(take());if(!valid){err="bad patch snapshot entry";return false;}}
    if(i!=size){err="trailing patch bytes";return false;}
    p.key="ios-aot "+cs_aot_bytes_digest(bytes);
    out=std::move(p);return true;
}
}
