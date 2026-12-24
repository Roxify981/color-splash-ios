#include "CSIOSNativeModsPage.hpp"
#include "CSIOSNativeTitlePage.h"
#include <cassert>
#include <map>
#include <cstring>
using namespace csios;
namespace {
const CSDialogPageHooks* registered=nullptr;
class Backend final:public NativeModTarget,public NativeModCatalogTarget {
public:
    std::shared_ptr<const NativeModCatalogSnapshot> catalog;
    std::map<ModId,ModInfo> infos;
    ModAction called=ModAction::none;ModId id=0;uint64_t token=0;bool confirmation=false;
    unsigned drains=0;
    std::shared_ptr<const NativeModCatalogSnapshot> snapshotCatalog()const noexcept override{return catalog;}
    void drainCompletions()noexcept override{++drains;}
    ModInfo inspect(ModId x)const noexcept override{auto it=infos.find(x);return it==infos.end()?ModInfo{}:it->second;}
    bool op(uint64_t t,ModAction a,ModId m=0)noexcept{token=t;called=a;id=m;return true;}
    bool scanDroppedAtSafePoint(uint64_t t)noexcept override{return op(t,ModAction::scanDropped);}
    bool chooseFiles(uint64_t t)noexcept override{return op(t,ModAction::importFromFiles);}
    bool importDiscovered(uint64_t t,ModId d)noexcept override{return op(t,ModAction::importDiscovered,d);}
    bool confirmImportTarget(uint64_t t,bool accept)noexcept override{confirmation=accept;return t==token;}
    bool convert(uint64_t t,ModId m)noexcept override{return op(t,ModAction::convertOnce,m);}
    bool changeOverlay(uint64_t t,ModId m,ModAction a)noexcept override{return op(t,a,m);}
    void rows(uint64_t revision,std::vector<NativeModCatalogRow> rows){auto value=std::make_shared<NativeModCatalogSnapshot>();value->revision=revision;value->rows=std::move(rows);catalog=value;}
};
bool enabled(const CSDialogPresentation& p,unsigned n){return p.enabledMask&(1u<<n);}
}
extern "C" void cs_native_settings_register_page(unsigned kind,const CSDialogPageHooks* hooks){assert(kind==CS_NATIVE_TITLE_MODS && !registered && hooks);registered=hooks;}
int main(){
    Backend b;TitlePageGate gate;TitleModActions actions(b,gate);b.rows(1,{});
    assert(registerNativeModsPage(actions,b)&&registered);assert(!registerNativeModsPage(actions,b));
    assert(!registered->open(0));auto token=cs_native_title_page_begin(CS_NATIVE_TITLE_MODS);assert(token&&registered->open(token));
    CSDialogPresentation p{};auto show=[&]{assert(registered->presentation(token,&p));};auto tap=[&](unsigned s){return registered->activate(token,s);};
    show();assert(std::strcmp(p.header,"Mods")==0&&enabled(p,CS_DIALOG_PRIMARY0)&&!enabled(p,CS_DIALOG_PRIMARY1));
    assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_HANDLED&&b.called==ModAction::importFromFiles);
    const auto first=b.token;show();assert(!enabled(p,CS_DIALOG_PRIMARY0)&&std::strcmp(p.detail,"Opening Files")==0);
    assert(actions.didSelectFiles(first)&&actions.requireTargetConfirmation(first));show();assert(enabled(p,CS_DIALOG_PRIMARY0)&&enabled(p,CS_DIALOG_PRIMARY1));
    assert(tap(CS_DIALOG_PRIMARY1)==CS_DIALOG_HANDLED&&!b.confirmation);assert(actions.complete(first,ModCompletion::cancelled));
    b.infos[11]={ModCompatibility::ready,false,false,ModPreference::userDisabled,ModCatalogStatus::disabled};
    b.infos[22]={ModCompatibility::ready,true,false,ModPreference::defaultUse,ModCatalogStatus::active};
    b.infos[44]={ModCompatibility::needsConversion,false,false,ModPreference::defaultUse,ModCatalogStatus::needsReview};
    b.rows(2,{{11,"First HD pack",false,false,true},{22,"Second",false,true,false},{33,"Dropped",true,false,false},{44,"Convertible",false,false,false}});
    show();assert(enabled(p,CS_DIALOG_PRIMARY1)&&std::strstr(p.detail,"Disabled"));assert(tap(CS_DIALOG_PRIMARY1)==CS_DIALOG_HANDLED);
    show();assert(std::strcmp(p.labels[0],"Enable")==0&&!enabled(p,CS_DIALOG_PRIMARY1)&&enabled(p,CS_DIALOG_PRIMARY2));
    // Backend changes the immutable catalog before the user taps. Reject stale display.
    b.rows(3,{{11,"First HD pack",false,false,true},{22,"Second",false,true,false},{33,"Dropped",true,false,false},{44,"Convertible",false,false,false}});
    assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_UNAVAILABLE);show();assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_HANDLED&&b.called==ModAction::enable&&b.id==11);
    auto op=b.token;b.infos[11].pendingOverlayChange=true;b.infos[11].preference=ModPreference::userEnabled;b.infos[11].status=ModCatalogStatus::queuedForReload;
    assert(actions.complete(op,ModCompletion::queuedForReload));show();assert(std::strcmp(p.labels[0],"Disable")==0&&std::strstr(p.detail,"Queued")&&!(p.selectedMask&1));
    assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_HANDLED&&b.called==ModAction::disable&&b.id==11);
    op=b.token;b.infos[11].pendingOverlayChange=false;b.infos[11].preference=ModPreference::userDisabled;b.infos[11].status=ModCatalogStatus::disabled;assert(actions.complete(op,ModCompletion::queuedForReload));
    show();assert(tap(CS_DIALOG_OK)==CS_DIALOG_HANDLED);show();assert(tap(CS_DIALOG_SECONDARY1)==CS_DIALOG_HANDLED);show();assert(std::strstr(p.detail,"Active"));
    assert(tap(CS_DIALOG_PRIMARY1)==CS_DIALOG_HANDLED);show();assert(enabled(p,CS_DIALOG_PRIMARY1)&&!enabled(p,CS_DIALOG_PRIMARY2));
    assert(tap(CS_DIALOG_PRIMARY1)==CS_DIALOG_HANDLED&&b.called==ModAction::moveEarlier&&b.id==22);assert(actions.complete(b.token,ModCompletion::queuedForReload));
    show();assert(tap(CS_DIALOG_OK)==CS_DIALOG_HANDLED);show();assert(tap(CS_DIALOG_SECONDARY1)==CS_DIALOG_HANDLED);show();assert(tap(CS_DIALOG_PRIMARY1)==CS_DIALOG_HANDLED);show();assert(std::strcmp(p.labels[0],"Import pack")==0);
    assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_HANDLED&&b.called==ModAction::importDiscovered&&b.id==33);assert(actions.complete(b.token,ModCompletion::imported));
    show();assert(tap(CS_DIALOG_OK)==CS_DIALOG_HANDLED);show();assert(tap(CS_DIALOG_SECONDARY1)==CS_DIALOG_HANDLED);show();assert(tap(CS_DIALOG_PRIMARY1)==CS_DIALOG_HANDLED);show();assert(std::strcmp(p.labels[0],"Convert once")==0);
    assert(tap(CS_DIALOG_PRIMARY0)==CS_DIALOG_HANDLED&&b.called==ModAction::convertOnce&&b.id==44);assert(actions.complete(b.token,ModCompletion::converted));
    show();assert(tap(CS_DIALOG_OK)==CS_DIALOG_HANDLED);show();assert(tap(CS_DIALOG_OK)==CS_DIALOG_BACK_ROOT);cs_native_title_page_end(token,CS_NATIVE_TITLE_MODS);
    assert(!registered->presentation(token,&p));auto other=cs_native_title_page_begin(CS_NATIVE_TITLE_VIDEO);assert(other&&!registered->open(other));cs_native_title_page_end(other,CS_NATIVE_TITLE_VIDEO);
    auto newToken=cs_native_title_page_begin(CS_NATIVE_TITLE_MODS);assert(newToken>token&&registered->open(newToken));assert(registered->activate(token,CS_DIALOG_PRIMARY0)==CS_DIALOG_UNAVAILABLE);
    cs_native_title_page_invalidate();registered->close(newToken);auto finalToken=cs_native_title_page_begin(CS_NATIVE_TITLE_MODS);assert(finalToken>newToken&&registered->open(finalToken));registered->close(finalToken);cs_native_title_page_end(finalToken,CS_NATIVE_TITLE_MODS);assert(b.drains>0);
}
