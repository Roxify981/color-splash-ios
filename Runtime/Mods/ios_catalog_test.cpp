#include "CSIOSModCatalog.hpp"
#include "CSIOSContentMods.hpp"
#include "CSIOSModCompatibility.h"
#include "ios_compatibility_fixture.hpp"
#include <chrono>
#include <iostream>

int main(){
    using namespace cs_ios_mod_catalog;
    const auto root=fs::temp_directory_path()/("cs-catalog-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
    const auto base=root/"Game/content",packs=root/"Private/ContentPacks",prefs=root/"Private/Prefs";
    const std::string aID="pack-"+std::string(48,'a'),aSource="source-"+std::string(48,'a'),bID="pack-"+std::string(48,'b'),bSource="source-"+std::string(48,'b');
    const std::string sha(64,'1'),title="000500001f600a00";const fs::path rel="Graphics/Synthetic.bfres.lz";
    write(base/rel,nativeGraphics());write(packs/aID/"content"/rel,nativeGraphics('A',2));write(packs/bID/"content"/rel,nativeGraphics('A',3));
    std::string error;
    assert(cs_ios_bind_content_compatibility(base.c_str(),packs.c_str(),title.c_str(),16));
    assert(cs_ios_content_mods::initialize(packs.string(),{title,16},error));
    assert(initialize(prefs.string(),packs.string(),{title,16}));
    auto add=[&](uint64_t scan,const std::string& id,const std::string& source){return cs_ios_mod_add_scan_item(scan,source.c_str(),source.c_str(),id.c_str(),sha.c_str(),CS_IOS_SCAN_READY);};
    uint64_t scan=cs_ios_mod_begin_scan();assert(scan!=0&&cs_ios_mod_begin_scan()==0);
    assert(add(scan,bID,bSource)&&add(scan,aID,aSource));
    assert(cs_ios_mod_finish_scan(scan,true));
    auto s=snapshot();assert(s&&s->lastScanComplete&&s->lowToHigh.size()==2);
    assert(s->lowToHigh[0].sourceID==aSource&&s->lowToHigh[1].sourceID==bSource);
    assert(s->lowToHigh[0].info.enabled&&s->lowToHigh[1].info.enabled);
    assert(cs_ios_mod_source_ready(aSource.c_str())&&cs_ios_mod_source_ready(bSource.c_str()));
    assert(cs_ios_content_mods::store()->snapshot()->active.size()==2);
    const auto a=s->lowToHigh[0].id,b=s->lowToHigh[1].id;
    markGuestStarted();assert(change(a,csios::ModAction::disable));
    assert(cs_ios_mod_opted_out(aSource.c_str())&&inspect(a).enabled&&inspect(a).pendingOverlayChange);
    assert(cs_ios_content_mods::store()->snapshot()->active.size()==2); // no live replacement
    assert(change(b,csios::ModAction::moveEarlier));
    assert(inspect(b).pendingOverlayChange);
    std::ifstream input(prefs);std::string all((std::istreambuf_iterator<char>(input)),{});assert(all.find("D "+aSource)!=std::string::npos);
    scan=cs_ios_mod_begin_scan();assert(scan&&add(scan,aID,aSource));
    assert(!cs_ios_mod_finish_scan(scan,false));s=snapshot();assert(s->lowToHigh.size()==2&&!s->lastScanComplete);
    scan=cs_ios_mod_begin_scan();assert(scan&&add(scan,bID,bSource));
    assert(cs_ios_mod_finish_scan(scan,true));s=snapshot();assert(s->lowToHigh.size()==2); // removed A still live until next cold start
    assert(inspect(a).enabled&&inspect(a).pendingOverlayChange);
    assert(!cs_ios_mod_source_ready(aSource.c_str())&&cs_ios_mod_source_ready(bSource.c_str()));
    assert(change(a,csios::ModAction::disable)&&cs_ios_mod_opted_out(aSource.c_str()));
    assert(!cs_ios_mod_add_scan_item(scan,aSource.c_str(),"bad",aID.c_str(),sha.c_str(),CS_IOS_SCAN_READY));
    assert(cs_ios_content_mods::store()->snapshot()->active.size()==2);
    std::cout<<"native catalog cold-boot publication, persisted opt-out and runtime queue fixtures passed\n";
}
