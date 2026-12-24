#include "CSIOSNativeModProvider.h"
#include "CSIOSModCatalog.hpp"
#include "CSNativeSettingsDialog.h"
#include "CSIOSNativeTitlePage.h"
#include <cassert>
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
namespace {
std::shared_ptr<const cs_ios_mod_catalog::Snapshot> visible;
std::atomic<unsigned> changed{0};
const CSDialogPageHooks* page=nullptr;
uint64_t chosen=0;
bool picker(uint64_t token){chosen=token;return cs_ios_mod_page_post_event(token,CS_IOS_MOD_PAGE_SELECTED_FILES,0);}
bool confirm(uint64_t token,bool accept){return cs_ios_mod_page_post_event(token,CS_IOS_MOD_PAGE_COMPLETED,accept?CS_IOS_MOD_PAGE_IMPORTED:CS_IOS_MOD_PAGE_CANCELLED);}
}
namespace cs_ios_mod_catalog {
std::shared_ptr<const Snapshot> snapshot()noexcept{return std::atomic_load(&visible);}
csios::ModInfo inspect(csios::ModId id)noexcept{auto snap=snapshot();if(snap)for(const auto& r:snap->lowToHigh)if(r.id==id)return r.info;return {};}
bool change(csios::ModId id,csios::ModAction action)noexcept{
    auto snap=snapshot();if(!snap||snap->lowToHigh.empty()||snap->lowToHigh[0].id!=id||action!=csios::ModAction::disable)return false;
    auto next=std::make_shared<Snapshot>(*snap);++next->generation;auto& info=next->lowToHigh[0].info;
    info.preference=csios::ModPreference::userDisabled;info.pendingOverlayChange=true;info.status=csios::ModCatalogStatus::queuedForReload;
    std::atomic_store(&visible,std::shared_ptr<const Snapshot>(next));changed.fetch_add(1);return true;
}
}
extern "C" void cs_ios_schedule_dropped_mods_scan(){}
extern "C" void cs_native_settings_register_page(unsigned kind,const CSDialogPageHooks* hooks){assert(kind==CS_NATIVE_TITLE_MODS&&!page&&hooks);page=hooks;}
int main(){
    assert(!cs_ios_register_native_mods_page()); // no fake catalog
    auto initial=std::make_shared<cs_ios_mod_catalog::Snapshot>();initial->generation=1;
    cs_ios_mod_catalog::Row row;row.id=17;row.name="Texture fixture";row.sourceID="source";row.installedID="installed";row.info={csios::ModCompatibility::ready,true,false,csios::ModPreference::defaultUse,csios::ModCatalogStatus::active};initial->lowToHigh.push_back(row);
    std::atomic_store(&visible,std::shared_ptr<const cs_ios_mod_catalog::Snapshot>(initial));
    assert(cs_ios_register_native_mods_page()&&page);assert(!cs_ios_register_native_mods_page());
    uint64_t token=cs_native_title_page_begin(CS_NATIVE_TITLE_MODS);assert(token&&page->open(token));
    CSDialogPresentation p{};auto show=[&]{assert(page->presentation(token,&p));};auto tap=[&](unsigned s){return page->activate(token,s);};
    show();assert(!(p.enabledMask&(1u<<CS_DIALOG_PRIMARY0))&&(p.enabledMask&(1u<<CS_DIALOG_PRIMARY1))); // genuine picker not registered
    assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_UNAVAILABLE);
    CSIOSModPageBackendHooks hooks{};hooks.chooseFiles=picker;hooks.confirmTarget=confirm;assert(cs_ios_mod_page_register_backend(&hooks));assert(!cs_ios_mod_page_register_backend(&hooks));
    show();assert(p.enabledMask&(1u<<CS_DIALOG_PRIMARY0));assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_HANDLED&&chosen);
    show();assert(std::strcmp(p.detail,"Validating content")==0);
    assert(cs_ios_mod_page_post_event(chosen,CS_IOS_MOD_PAGE_REQUIRE_CONFIRMATION,0));show();assert(std::strcmp(p.header,"Confirm content pack")==0);
    assert(tap(CS_DIALOG_PRIMARY1)==CS_DIALOG_HANDLED);show();assert(!cs_ios_mod_page_post_event(chosen,CS_IOS_MOD_PAGE_COMPLETED,CS_IOS_MOD_PAGE_CANCELLED));
    assert(tap(CS_DIALOG_PRIMARY1)==CS_DIALOG_HANDLED);show();assert(std::strcmp(p.labels[0],"Disable")==0);
    assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_HANDLED);
    for(int i=0;i<300&&(!changed.load()||std::strcmp(p.detail,"Queued for reload"));++i){show();std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    show();assert(changed.load()==1&&std::strcmp(p.detail,"Queued for reload")==0&&!(p.selectedMask&1));
    assert(tap(CS_DIALOG_OK)==CS_DIALOG_HANDLED);show();assert(tap(CS_DIALOG_OK)==CS_DIALOG_BACK_ROOT);cs_native_title_page_end(token,CS_NATIVE_TITLE_MODS);
}
