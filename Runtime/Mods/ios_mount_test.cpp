#include "CSIOSContentMods.hpp"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>
using namespace colorsplash;
int main(){
    namespace m=cs_ios_content_mods;
    assert(m::file("foo.dat").empty()&&m::activeSaveStateKey().empty());
    assert(m::writableGuestPath("/vol/save/user/data.bin")&&m::writableGuestPath("/vol/storage_mlc01/sys"));
    for(const char* p:{"/vol/content/foo","/vol/code/main.rpx","/vol/meta/meta.xml","/vol/save/../../content/foo","/vol/savefoo/x","relative/path","/vol/storage_mlc01/../content/file"})assert(!m::writableGuestPath(p));
    char tmp[]="/tmp/cs_mount_test_XXXXXX";assert(::mkdtemp(tmp));auto root=modfs::path(tmp);modfs::create_directories(root/"one/content/Sub");std::ofstream(root/"one/content/Sub/Texture.bfres")<<"synthetic data";
    std::string error;assert(m::initialize(root.string(),{"000500001f600b00",0},error));assert(!m::initialize(root.string(),{"000500001f600b00",0},error));
    auto s=m::store();assert(s);ModPack p{"one","fixture","000500001f600b00",std::string(64,'a'),0,false,true};assert(s->activate({p}).success);
    assert(m::file("sub/texture.BFRES")== (root/"one/content/Sub/Texture.bfres").string());
    assert(m::directory("sub")== (root/"one/content/Sub").string()&&m::entries("SUB").size()==1);
    assert(m::file("missing").empty()&&!m::activeSaveStateKey().empty());
    p.enabled=false;assert(s->activate({p}).success&&m::file("sub/texture.bfres").empty()&&m::activeSaveStateKey().empty());
    modfs::remove_all(root);std::cout<<"iOS read-only content mount checks passed.\n";
}
