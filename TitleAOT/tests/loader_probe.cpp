// Original synthetic host test. Does not execute any original guest title code.
#include "recomp_table.h"
#include "cs_aot_patch.h"
#include "loader.h"
#include "../gameid.h"
#include <cassert>
#include <cstdio>
#include <cstring>
namespace recomp {
static const CodePatch* current=nullptr;
void set_code_patch(const CodePatch* p){current=p;}
const CodePatch* code_patch(){return current;}
}
namespace gameid {
std::string sha256_file(const std::string& p){return p=="synthetic-match"?std::string(64,'a'):std::string(64,'b');}
const Build* by_sha256(const std::string& h){
    static const Build b{release::Id::CS_USA,0x1000,"toy"};
    return h==std::string(64,'a') ? &b : nullptr;
}
bool select(const std::string& h,uint32_t e){return h==std::string(64,'a')&&e==0x1000;}
}
extern "C" {
static uint8_t mem[1]={2};
uint8_t* g_ppc_mem_base=mem;
void imp_fake_Add(Cpu* c){c->value+=10;}
}
int main(int argc,char** argv) {
    assert(argc==2);recomp::CodePatch p;std::string err;
    assert(recomp::cs_aot_read_patch(argv[1],p,err));recomp::set_code_patch(&p);
    assert(recomp::load_game_code("synthetic-match","",err));
    assert(!recomp::load_game_code("synthetic-wrong","",err));
    p.writes[0].bytes[0]^=1;
    assert(!recomp::load_game_code("synthetic-match","",err));p.writes[0].bytes[0]^=1;
    assert(recomp::load_game_code("synthetic-match","",err));
    assert(g_recomp_func_count==2 && g_recomp_import_count==2 && g_recomp_entry_point==0x1000);
    assert(g_recomp_funcs[0].addr==0x1000 && g_recomp_funcs[1].addr==0x2000);
    assert(std::strcmp(g_recomp_imports[1].lib,"my\"lib")==0 &&
           g_recomp_imports[1].addr==0x5000 && !g_recomp_imports[1].fn);
    Cpu c{1};g_recomp_funcs[0].fn(&c);assert(c.value==3);
    g_recomp_funcs[1].fn(&c);assert(c.value==15);
    puts("PASS: offline generated static table linked with synthetic functions; exact title and patch mismatch rejected");
}
