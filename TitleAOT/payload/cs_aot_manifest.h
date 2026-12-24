#pragma once
#include "cs_aot_patch.h"
#include "emit.h"
#include "../release.h"
#include "target.h"
#include <set>

namespace recomp {
inline std::string cs_aot_hex32(uint32_t value) {
    char b[9];std::snprintf(b,sizeof b,"%08X",value);return b;
}
// Call only from compile_game after the successful same Plan's objects exist.
inline bool cs_aot_emit_manifest(const Program& prog,const std::vector<std::string>& objects,
                                  const std::string& path,std::string& err) {
    std::string patchDigest;
    if(!cs_aot_patch_digest(prog.patch,patchDigest,err))return false;
    if(prog.entries.empty() || objects.empty()){err="empty AOT result";return false;}
    std::set<std::string> names;
    const std::string tmp=path+".tmp";
    std::ofstream f(tmp,std::ios::trunc);
    f<<"CS_AOT_V1\n"<<"target "<<kTargetTriple<<"\n"<<"rpx "<<prog.sha256
     <<"\nentry "<<cs_aot_hex32(prog.entry)<<"\npatch "<<patchDigest<<"\n";
    for(uint32_t a:prog.entries) {
        const uint32_t usa=release::usa_code(a);
        const auto sym=std::string(usa?"f_":"f_E")+cs_aot_hex32(usa?usa:a);
        if(!names.insert(sym).second){err="duplicate analyzed guest symbol";return false;}
        f<<"function "<<cs_aot_hex32(a)<<" "<<sym<<"\n";
    }
    for(const auto& [slot,im]:prog.imports) {
        if(im.lib.empty() || im.name.empty()){err="empty import identity";return false;}
        const std::string symbol=im.function?import_symbol(im):"-";
        f<<"import "<<cs_aot_hex32(slot)<<" "<<cs_aot_hex32(im.function?slot:im.dataAddr)<<" "
         <<(im.function?1:0)<<" "<<symbol<<" "<<cs_aot_hex(im.lib.data(),im.lib.size())
         <<" "<<cs_aot_hex(im.name.data(),im.name.size())<<"\n";
    }
    for(const auto& file:objects)f<<"object "<<file<<"\n";
    f.close();
    if(!f || std::rename(tmp.c_str(),path.c_str())){err="cannot publish AOT manifest";return false;}
    return true;
}
}
