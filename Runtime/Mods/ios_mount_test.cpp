#include "CSIOSContentMods.hpp"
#include <cassert>
#include "../../QA/CSTempFixture.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
using namespace colorsplash;
int main(){
    namespace m=cs_ios_content_mods;
    assert(m::file("foo.dat").empty()&&m::activeSaveStateKey().empty());
    assert(m::writableGuestPath("/vol/save/user/data.bin")&&m::writableGuestPath("/vol/storage_mlc01/sys"));
    for(const char* p:{"/vol/content/foo","/vol/code/main.rpx","/vol/meta/meta.xml","/vol/save/../../content/foo","/vol/savefoo/x","relative/path","/vol/storage_mlc01/../content/file"})assert(!m::writableGuestPath(p));
    // Exercise a real lexical parent alias even on hosts whose temp filesystem
    // is already canonical. Production normalizes its ordinary pack root and
    // publishes the exact physical path, not the caller's spelling.
    auto fixture=csqa::temporaryFixture("cs_mount_test");auto root=fixture/"physical/packs";
    modfs::create_directories(root/"one/content/Sub");std::ofstream(root/"one/content/Sub/Texture.bfres")<<"synthetic data";
    modfs::create_directory_symlink(fixture/"physical",fixture/"alias");auto aliased=fixture/"alias/packs";
    assert(aliased!=root&&modfs::canonical(aliased)==root);
    std::string error;assert(m::initialize(aliased.string(),{"000500001f600b00",0},error));assert(!m::initialize(root.string(),{"000500001f600b00",0},error));
    auto s=m::store();assert(s);ModPack p{"one","fixture","000500001f600b00",std::string(64,'a'),0,false,true};assert(s->activate({p}).success);
    const auto file=root/"one/content/Sub/Texture.bfres",dir=root/"one/content/Sub";
    const auto resolved=m::file("sub/texture.BFRES");assert(resolved==file.string()&&m::file("SUB/Texture.bfres")==file.string());
    std::ifstream selected(resolved);std::string text;std::getline(selected,text);assert(text=="synthetic data");
    auto entries=m::entries("SUB");assert(m::directory("sub")==dir.string()&&entries.size()==1&&entries[0].host==file&&entries[0].displayName=="Texture.bfres"&&!entries[0].directory);
    assert(m::file("missing").empty()&&!m::activeSaveStateKey().empty());
    p.enabled=false;assert(s->activate({p}).success&&m::file("sub/texture.bfres").empty()&&m::activeSaveStateKey().empty());
    modfs::remove_all(fixture);std::cout<<"iOS read-only content mount checks passed.\n";
}
