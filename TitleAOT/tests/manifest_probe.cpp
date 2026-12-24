// Synthetic analyzed plan fixture; upstream Program declarations and SHA256 only.
#include "cs_aot_manifest.h"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace recomp {
static const CodePatch* current=nullptr;
void set_code_patch(const CodePatch* p){current=p;}
const CodePatch* code_patch(){return current;}
std::string import_symbol(const Import&){return "imp_fake_Add";}
}
namespace release { uint32_t usa_code(uint32_t a){return a==0x1000?0x9000:0;} }

int main(int argc,char** argv) {
    assert(argc==3);std::string dir=argv[1],object=argv[2],err,h0,h1;
    recomp::CodePatch p;
    p.caveLo=0x8000;p.caveHi=0x9000;
    p.writes.push_back({0x8100,{1,2,3,4}});p.entries.push_back(0x8100);
    assert(recomp::cs_aot_write_patch(&p,dir+"/trusted-test-patch",err));
    recomp::CodePatch roundtrip;
    assert(recomp::cs_aot_read_patch(dir+"/trusted-test-patch",roundtrip,err));
    assert(recomp::cs_aot_patch_digest(&p,h0,err) &&
           recomp::cs_aot_patch_digest(&roundtrip,h1,err) && h0==h1);
    roundtrip.writes[0].bytes[0]^=1;
    assert(recomp::cs_aot_patch_digest(&roundtrip,h1,err) && h0!=h1);
    {std::ofstream f(dir+"/bad-patch");f<<"bad";}
    assert(!recomp::cs_aot_read_patch(dir+"/bad-patch",roundtrip,err));
    recomp::Program prog;
    prog.sha256=std::string(64,'a');prog.entry=0x1000;
    prog.entries={0x1000,0x2000};prog.patch=&p;
    prog.imports[0x3000]={"fake","Add",true,0};
    prog.imports[0x4000]={"my\"lib","data",false,0x5000};
    assert(recomp::cs_aot_emit_manifest(prog,{object},dir+"/cs-aot-manifest.txt",err));
    puts("PASS: canonical patch round trip/digest and exact normalized/fallback guest/import manifest");
}
