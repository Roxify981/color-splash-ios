// Original static loader; do not link upstream ORC loader into device target.
#include "loader.h"
#include "cs_aot_patch.h"
#include "../gameid.h"
#include "recomp_table.h"
#include <algorithm>

extern "C" {
extern const char cs_aot_rpx_sha256[];
extern const char cs_aot_builtin_patch_sha256[];
}

namespace recomp {
bool load_game_code(const std::string& rpxPath,const std::string&,std::string& err) {
    const auto digest=gameid::sha256_file(rpxPath);
    const auto* known=gameid::by_sha256(digest);
    if(digest.empty() || digest!=cs_aot_rpx_sha256 || !known || known->entry!=g_recomp_entry_point ||
       !gameid::select(digest,g_recomp_entry_point)) {
        err="RPX does not match the statically linked title";return false;
    }
    std::string patch;
    if(!cs_aot_patch_digest(code_patch(),patch,err)) return false;
    if(patch!=cs_aot_builtin_patch_sha256) {
        err="built-in guest patch configuration differs from the offline AOT build";return false;
    }
    if(!g_recomp_funcs || !g_recomp_func_count || !g_recomp_entry_point ||
       (g_recomp_import_count && !g_recomp_imports)) {
        err="static AOT dispatch table missing";return false;
    }
    bool entry=false;
    for(unsigned i=0;i<g_recomp_func_count;++i) {
        const auto& fn=g_recomp_funcs[i];
        if(!fn.fn || (i && g_recomp_funcs[i-1].addr>=fn.addr)) {err="invalid AOT function table";return false;}
        if(fn.addr==g_recomp_entry_point)entry=true;
    }
    if(!entry){err="linked entry point missing";return false;}
    for(unsigned i=0;i<g_recomp_import_count;++i) {
        const auto& im=g_recomp_imports[i];
        if(!im.lib || !im.name || (i && g_recomp_imports[i-1].slot>=im.slot) ||
           (im.is_func && (!im.fn || im.addr!=im.slot))) {err="invalid AOT import table";return false;}
    }
    return true;
}
}
