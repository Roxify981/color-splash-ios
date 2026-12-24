// Independent cross-component test: title menu operations -> overlay snapshots -> fixture bytes.
// Only this harness supplies the title menu/backend wiring; not a game adapter.
#include "CSTitleModActions.hpp"
#include "CSModOverlay.hpp"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iterator>
using namespace csios;
using namespace colorsplash;
namespace fsys=std::filesystem;
static const std::string tid="000500001f600a00";
static void writeFixture(const fsys::path& p,const char* data) { fsys::create_directories(p.parent_path());std::ofstream f(p); f<<data; assert(f.good()); }
static std::string text(const fsys::path& p) {std::ifstream f(p);assert(f.good()); return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};}
struct FixtureTarget final : NativeModTarget {
    ModOverlay overlay;
    std::vector<ModPack> packs;
    explicit FixtureTarget(const fsys::path& p) : overlay(p,{tid,16}) {
        for(auto id: {1,2}) { ModPack e; e.id=id==1?"low":"high";e.name=e.id;e.targetTitleID=tid;e.targetVersion=16;e.contentSHA256=std::string(64,id==1?'1':'2');packs.push_back(e); }
    }
    ModInfo inspect(ModId id) const noexcept override {
        if(id==0||id>2) return {};
        return {ModCompatibility::ready,packs[id-1].enabled};
    }
    bool chooseFiles(uint64_t) noexcept override{return false;}
    bool convert(uint64_t,ModId) noexcept override{return false;}
    bool scanDroppedAtSafePoint(uint64_t) noexcept override{return false;}
    bool importDiscovered(uint64_t,ModId) noexcept override{return false;}
    bool confirmImportTarget(uint64_t,bool) noexcept override{return false;}
    bool changeOverlay(uint64_t,ModId id,ModAction action) noexcept override {
        if(id<1 || id>2 || (action!=ModAction::enable&&action!=ModAction::disable)) return false;
        auto next=packs;next[id-1].enabled=action==ModAction::enable;
        auto result=overlay.activate(next);if(!result.success)return false;
        packs.swap(next);return true;
    }
};
int main() {
    char name[]="/tmp/cs-qamods-XXXXXXXX";char* tmp=mkdtemp(name);assert(tmp);
    fsys::path root(tmp), base=root/"base"/"field"/"texture.data", packs=root/"packs";
    const std::string key="field/texture.data";
    writeFixture(base,"base");writeFixture(packs/"low"/"content"/key,"low");writeFixture(packs/"high"/"content"/key,"high");
    FixtureTarget target(packs); TitlePageGate gate; TitleModActions menu(target,gate);
    auto observed=[&](){return text(target.overlay.snapshot()->file(key).value_or(base));};
    auto change=[&](ModAction a,ModId id){
        assert(menu.activate(1,a,id)==ModRequest::accepted);
        assert(menu.complete(menu.operation().token,ModCompletion::applied));
    };
    assert(observed()=="base" && menu.activate(1,ModAction::enable,2)==ModRequest::inactive);
    assert(menu.openVerifiedTitlePage(1));
    change(ModAction::enable,1);auto low=target.overlay.snapshot();assert(observed()=="low");
    change(ModAction::enable,2);auto high=target.overlay.snapshot();assert(observed()=="high");
    assert(low->generation!=high->generation && low->contentSignature!=high->contentSignature);
    assert(text(*low->file(key))=="low"); // old snapshot remains usable while in flight
    change(ModAction::disable,2);assert(observed()=="low");
    change(ModAction::disable,1);assert(observed()=="base"&&text(base)=="base");
    menu.closeTitlePage(1);assert(menu.activate(1,ModAction::enable,2)==ModRequest::inactive);
    fsys::remove_all(root); // only this test's unique synthetic scratch directory
}
