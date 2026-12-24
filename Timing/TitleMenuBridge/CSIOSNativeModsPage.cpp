#include "CSIOSNativeModsPage.hpp"
#include "CSIOSNativeTitlePage.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <unordered_set>

namespace csios {
namespace {
constexpr size_t maxRows=1024;
// The genuine title dialog has bounded existing text slots; avoid control
// characters and embedded UTF-8 fragments. Keep the exact pack identity only
// in the underlying opaque backend row, not a truncated display label.
template<size_t N> void put(char (&dst)[N],const std::string& value) noexcept {
    size_t n=0;
    for(unsigned char c:value){
        if(n+1>=N)break;
        if(c>=32 && c<=126)dst[n++]=static_cast<char>(c);
        else if((c&0xc0)!=0x80)dst[n++]='?';
    }
    dst[n]=0;
}
const char* statusText(const ModInfo& info,bool discovered) noexcept {
    if(info.preference==ModPreference::userDisabled&&!info.pendingOverlayChange)return "Disabled";
    if(info.pendingOverlayChange||info.status==ModCatalogStatus::queuedForReload)return "Queued for reload";
    switch(info.status){
        case ModCatalogStatus::validating:return "Validating";
        case ModCatalogStatus::converting:return "Converting";
        case ModCatalogStatus::needsReview:return "Needs review";
        case ModCatalogStatus::failed:return "Failed";
        default:break;
    }
    if(info.enabled)return "Active";
    if(discovered)return "Discovered";
    switch(info.compatibility){
        case ModCompatibility::ready:return "Ready";
        case ModCompatibility::needsConversion:return "Needs conversion";
        case ModCompatibility::incompatible:return "Incompatible";
        default:return "Unavailable";
    }
}
const char* progressText(ModProgress p) noexcept {
    switch(p){
        case ModProgress::discoveringDropped:return "Scanning dropped packs";
        case ModProgress::choosingFile:return "Opening Files";
        case ModProgress::importing:return "Validating content";
        case ModProgress::confirmingTarget:return "Confirm title/revision";
        case ModProgress::cancelling:return "Cancelling";
        case ModProgress::converting:return "Preparing data";
        case ModProgress::applyingAtSafePoint:return "Waiting for safe reload";
        default:return "";
    }
}
const char* lastText(ModCompletion result) noexcept {
    switch(result){
        case ModCompletion::imported:return "Imported, not active";
        case ModCompletion::requiresExplicitConversion:return "Needs conversion";
        case ModCompletion::cancelled:return "Cancelled";
        case ModCompletion::converted:return "Converted, not active";
        case ModCompletion::queuedForReload:return "Queued for reload";
        case ModCompletion::failed:return "Operation failed";
        default:return ""; // 'applied' must be confirmed by actual backend status
    }
}
}

bool NativeModsPageController::active(uint64_t token) const noexcept {
    return token&&token==page_&&cs_native_title_page_active(token,CS_NATIVE_TITLE_MODS);
}
std::shared_ptr<const NativeModCatalogSnapshot> NativeModsPageController::currentCatalog(){
    auto actual=catalog_.snapshotCatalog();
    if(!actual||!actual->revision||actual->rows.size()>maxRows){checked_.reset();return {};}
    if(actual==checked_)return actual;
    std::unordered_set<ModId> seen;
    for(const auto& row:actual->rows){
        if(!row.id||!seen.insert(row.id).second||row.name.empty()||row.name.size()>512||
           (row.discovered&&(row.canMoveEarlier||row.canMoveLater))){checked_.reset();return {};}
    }
    checked_=actual;return actual;
}
const NativeModCatalogRow* NativeModsPageController::selected(const std::shared_ptr<const NativeModCatalogSnapshot>& rows){
    if(!rows||rows->rows.empty()){selected_=0;view_=View::catalog;return nullptr;}
    auto it=std::find_if(rows->rows.begin(),rows->rows.end(),[&](const auto& row){return row.id==selected_;});
    if(it==rows->rows.end()){it=rows->rows.begin();selected_=it->id;view_=View::catalog;}
    return &*it;
}
bool NativeModsPageController::open(uint64_t token){
    if(!token||!cs_native_title_page_active(token,CS_NATIVE_TITLE_MODS))return false;
    catalog_.drainCompletions();
    if(page_){if(active(page_))return false;close(page_);}
    if(!actions_.openVerifiedTitlePage(token))return false;
    page_=token;selected_=0;view_=View::catalog;rendered_={};return true;
}
void NativeModsPageController::close(uint64_t token) noexcept {
    if(token&&token==page_){actions_.closeTitlePage(token);page_=0;selected_=0;view_=View::catalog;rendered_={};checked_.reset();}
}
bool NativeModsPageController::presentation(uint64_t token,CSDialogPresentation& out){
    out={};if(!active(token))return false;
    catalog_.drainCompletions();
    auto op=actions_.operation();auto rows=currentCatalog();auto row=selected(rows);
    rendered_={};rendered_.page=token;rendered_.operationToken=op.token;rendered_.progress=op.progress;
    rendered_.row=row?row->id:0;rendered_.view=view_;rendered_.catalog=rows;
    auto offer=[&](unsigned slot,Choice choice,const std::string& title,bool enabled=true){
        put(out.labels[slot],title);if(enabled){out.enabledMask|=uint8_t(1u<<slot);rendered_.choices[slot]=choice;}
    };
    offer(CS_DIALOG_OK,Choice::back,"Back");
    if(op.progress!=ModProgress::idle){
        put(out.header,"Mods");put(out.detail,progressText(op.progress));
        if(op.progress==ModProgress::confirmingTarget){
            put(out.header,"Confirm content pack");
            offer(CS_DIALOG_PRIMARY0,Choice::confirmYes,"Accept");offer(CS_DIALOG_PRIMARY1,Choice::confirmNo,"Decline");
        }
        return true;
    }
    if(view_==View::catalog){
        const size_t n=rows?rows->rows.size():0;
        put(out.header,n?"Mods "+std::to_string(size_t(row-rows->rows.data())+1)+"/"+std::to_string(n):std::string("Mods"));
        if(row){auto info=actions_.catalogStatus(row->id);put(out.detail,std::string(statusText(info,row->discovered))+": "+row->name);}
        else {auto last=actions_.lastResult();auto label=lastText(last.completion);put(out.detail,*label?std::string(label):(rows?"Drop packs in Files":"Catalog unavailable"));}
        // Explicit import opens the real Files picker via the app backend.
        offer(CS_DIALOG_PRIMARY0,Choice::importFiles,"Import",catalog_.canImportFiles());
        offer(CS_DIALOG_PRIMARY1,Choice::manage,"Manage",row!=nullptr);
        // A refresh only asks for current cached catalog; scanning is a host safe-point policy.
        offer(CS_DIALOG_PRIMARY2,Choice::refresh,"Refresh list",rows!=nullptr);
        offer(CS_DIALOG_SECONDARY0,Choice::previous,"Previous",n>1);
        offer(CS_DIALOG_SECONDARY1,Choice::next,"Next",n>1);
        return true;
    }
    if(!row)return false;
    const auto info=actions_.catalogStatus(row->id);
    put(out.header,row->name);put(out.detail,statusText(info,row->discovered));
    if(row->discovered){
        offer(CS_DIALOG_PRIMARY0,Choice::importDrop,"Import pack",catalog_.canImportDiscovered(row->id));
        offer(CS_DIALOG_PRIMARY1,Choice::disable,"Disable",info.preference!=ModPreference::userDisabled&&(info.compatibility!=ModCompatibility::missing||info.enabled||info.pendingOverlayChange));
        return true;
    }
    const bool mayDisable=info.enabled||info.pendingOverlayChange||info.preference!=ModPreference::userDisabled;
    if(info.compatibility==ModCompatibility::needsConversion&&!info.enabled&&!info.pendingOverlayChange){
        offer(CS_DIALOG_PRIMARY0,Choice::convert,"Convert once",catalog_.canConvert(row->id));
        offer(CS_DIALOG_PRIMARY1,Choice::disable,"Disable",mayDisable);
    }else if(info.enabled||info.pendingOverlayChange||info.compatibility!=ModCompatibility::ready){
        offer(CS_DIALOG_PRIMARY0,Choice::disable,"Disable",mayDisable&&(info.compatibility!=ModCompatibility::missing||info.enabled||info.pendingOverlayChange));
    }else offer(CS_DIALOG_PRIMARY0,Choice::enable,"Enable");
    if(info.compatibility==ModCompatibility::ready&&!info.pendingOverlayChange){
        offer(CS_DIALOG_PRIMARY1,Choice::earlier,"Move earlier",row->canMoveEarlier);
        offer(CS_DIALOG_PRIMARY2,Choice::later,"Move later",row->canMoveLater);
    }
    if(info.enabled&&!info.pendingOverlayChange)out.selectedMask|=uint8_t(1u<<CS_DIALOG_PRIMARY0);
    return true;
}
unsigned NativeModsPageController::request(Choice choice,ModId id,uint64_t op){
    ModAction action=ModAction::none;
    switch(choice){
        case Choice::importFiles:action=ModAction::importFromFiles;id=0;break;
        case Choice::importDrop:action=ModAction::importDiscovered;break;
        case Choice::convert:action=ModAction::convertOnce;break;
        case Choice::enable:action=ModAction::enable;break;
        case Choice::disable:action=ModAction::disable;break;
        case Choice::earlier:action=ModAction::moveEarlier;break;
        case Choice::later:action=ModAction::moveLater;break;
        case Choice::confirmYes:case Choice::confirmNo:
            return actions_.confirmTarget(page_,op,choice==Choice::confirmYes)?CS_DIALOG_HANDLED:CS_DIALOG_UNAVAILABLE;
        default:return CS_DIALOG_UNAVAILABLE;
    }
    const auto result=actions_.activate(page_,action,id);
    return result==ModRequest::accepted||result==ModRequest::unchanged?CS_DIALOG_HANDLED:CS_DIALOG_UNAVAILABLE;
}
unsigned NativeModsPageController::activate(uint64_t token,unsigned slot){
    if(!active(token)||slot>=CS_DIALOG_SLOTS||rendered_.page!=token)return CS_DIALOG_UNAVAILABLE;
    catalog_.drainCompletions();
    const Choice choice=rendered_.choices[slot];if(choice==Choice::none)return CS_DIALOG_UNAVAILABLE;
    auto actual=actions_.operation();
    if(choice==Choice::back){
        if(actual.progress==ModProgress::idle&&view_==View::manage){view_=View::catalog;rendered_={};return CS_DIALOG_HANDLED;}
        close(token);return CS_DIALOG_BACK_ROOT;
    }
    // Reject stale clicks caused by async completion, row removal/order/name
    // changes, a replaced catalog, or another view. No stale opaque ID action.
    if(actual.token!=rendered_.operationToken||actual.progress!=rendered_.progress||view_!=rendered_.view)return CS_DIALOG_UNAVAILABLE;
    if(choice==Choice::confirmYes||choice==Choice::confirmNo){
        if(actual.progress!=ModProgress::confirmingTarget)return CS_DIALOG_UNAVAILABLE;
        return request(choice,0,actual.token);
    }
    if(actual.progress!=ModProgress::idle)return CS_DIALOG_UNAVAILABLE;
    auto rows=currentCatalog();if(rows!=rendered_.catalog)return CS_DIALOG_UNAVAILABLE;
    auto row=selected(rows);if((row?row->id:0)!=rendered_.row||view_!=rendered_.view)return CS_DIALOG_UNAVAILABLE;
    if(choice==Choice::refresh){rendered_={};return CS_DIALOG_HANDLED;}
    if(choice==Choice::manage&&row){view_=View::manage;rendered_={};return CS_DIALOG_HANDLED;}
    if((choice==Choice::previous||choice==Choice::next)&&row&&rows->rows.size()>1){
        auto i=size_t(row-rows->rows.data());auto n=rows->rows.size();selected_=rows->rows[(i+n+(choice==Choice::previous?n-1:1))%n].id;rendered_={};return CS_DIALOG_HANDLED;
    }
    return request(choice,row?row->id:0,actual.token);
}

namespace {
std::mutex registryLock;
std::unique_ptr<NativeModsPageController> pageOwner;
std::atomic<NativeModsPageController*> live{nullptr};
bool openHook(uint64_t token){try{auto p=live.load(std::memory_order_acquire);return p&&p->open(token);}catch(...){return false;}}
bool presentHook(uint64_t token,CSDialogPresentation* out){if(!out)return false;try{auto p=live.load(std::memory_order_acquire);return p&&p->presentation(token,*out);}catch(...){*out={};return false;}}
unsigned activateHook(uint64_t token,unsigned slot){try{auto p=live.load(std::memory_order_acquire);return p?p->activate(token,slot):static_cast<unsigned>(CS_DIALOG_UNAVAILABLE);}catch(...){return CS_DIALOG_UNAVAILABLE;}}
void closeHook(uint64_t token){auto p=live.load(std::memory_order_acquire);if(p)p->close(token);}
const CSDialogPageHooks hooks{openHook,presentHook,activateHook,closeHook};
}
bool registerNativeModsPage(TitleModActions& actions,NativeModCatalogTarget& catalog) noexcept {
    try{
        std::lock_guard<std::mutex> lk(registryLock);if(pageOwner)return false;
        pageOwner=std::make_unique<NativeModsPageController>(actions,catalog);
        live.store(pageOwner.get(),std::memory_order_release);
        cs_native_settings_register_page(CS_NATIVE_TITLE_MODS,&hooks);return true;
    }catch(...){return false;}
}
}
