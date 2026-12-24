#include "CSIOSNativeModProvider.h"
#include "CSIOSModCatalog.hpp"
#include "CSIOSNativeModsPage.hpp"
#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

// Existing production Swift automatic scan export. It queues the Files scan
// on the utility worker; the app owner already calls boot/resume independently.
extern "C" void cs_ios_schedule_dropped_mods_scan(void);
namespace {
using namespace csios;
using Clock=std::chrono::steady_clock;
std::mutex backendMutex;
CSIOSModPageBackendHooks installedHooks{};
bool haveHooks=false;
CSIOSModPageBackendHooks hooks() noexcept {try{std::lock_guard<std::mutex> l(backendMutex);return installedHooks;}catch(...){return {};}}
struct Event {uint64_t token;unsigned kind,result;};
static_assert(static_cast<unsigned>(ModCompletion::failed)==CS_IOS_MOD_PAGE_FAILED,"native mod completion ABI mismatch");
static_assert(static_cast<unsigned>(ModCompletion::queuedForReload)==CS_IOS_MOD_PAGE_QUEUED_RELOAD,"native mod completion ABI mismatch");
class Provider final:public NativeModTarget,public NativeModCatalogTarget {
    TitleModActions* actions_=nullptr;
    std::atomic<uint64_t> outstanding_{0};
    std::mutex queueMutex_;
    std::deque<Event> queue_;
    mutable std::shared_ptr<const cs_ios_mod_catalog::Snapshot> cachedSource_;
    mutable std::shared_ptr<const NativeModCatalogSnapshot> cachedView_;
    // The catalog view and scan polling are used only by the serialized guest
    // page owner; backend mutation runs on Swift/utility workers.
    uint64_t scanToken_=0,scanGeneration_=0;
    Clock::time_point scanDeadline_{};
    static constexpr size_t maxEvents=32;
    bool begin(uint64_t token) noexcept {
        uint64_t empty=0;return token&&outstanding_.compare_exchange_strong(empty,token,std::memory_order_acq_rel);
    }
    void abandon(uint64_t token) noexcept {
        outstanding_.compare_exchange_strong(token,0,std::memory_order_acq_rel);
    }
    bool row(ModId id,cs_ios_mod_catalog::Row& out) const noexcept {
        try{auto a=cs_ios_mod_catalog::snapshot();if(a)for(const auto& r:a->lowToHigh)if(r.id==id){out=r;return true;}}catch(...){}
        return false;
    }
public:
    void attach(TitleModActions& actions)noexcept{actions_=&actions;}
    ModInfo inspect(ModId id)const noexcept override{return cs_ios_mod_catalog::inspect(id);}
    std::shared_ptr<const NativeModCatalogSnapshot> snapshotCatalog()const noexcept override {
        // This is a cached immutable view, not a utility filesystem scan. The
        // page owner is serialized, so only it updates the cached pointers.
        try{
            auto a=cs_ios_mod_catalog::snapshot();
            if(!a){cachedSource_.reset();cachedView_.reset();return {};}
            if(a==cachedSource_)return cachedView_;
            auto view=std::make_shared<NativeModCatalogSnapshot>();view->revision=a->generation;
            view->rows.reserve(a->lowToHigh.size());
            for(const auto& r:a->lowToHigh){
                const bool discovered=r.installedID.empty()&&r.info.compatibility!=ModCompatibility::ready;
                view->rows.push_back({r.id,r.name,discovered,discovered?false:r.canMoveEarlier,discovered?false:r.canMoveLater});
            }
            cachedSource_=std::move(a);cachedView_=view;return view;
        }catch(...){return {};}
    }
    bool canImportFiles()const noexcept override{return hooks().chooseFiles!=nullptr;}
    bool canImportDiscovered(ModId id)const noexcept override{
        cs_ios_mod_catalog::Row r;return hooks().importDiscovered&&row(id,r)&&r.installedID.empty()&&r.info.compatibility!=ModCompatibility::incompatible;
    }
    bool canConvert(ModId id)const noexcept override{
        cs_ios_mod_catalog::Row r;return hooks().convertOnce&&row(id,r)&&r.info.compatibility==ModCompatibility::needsConversion;
    }
    bool post(uint64_t token,unsigned kind,unsigned result)noexcept{
        if(!token||token!=outstanding_.load(std::memory_order_acquire))return false;
        if(kind<CS_IOS_MOD_PAGE_SELECTED_FILES||kind>CS_IOS_MOD_PAGE_COMPLETED)return false;
        if(kind==CS_IOS_MOD_PAGE_COMPLETED?(result==CS_IOS_MOD_PAGE_NONE||result>CS_IOS_MOD_PAGE_FAILED):result!=0)return false;
        try{std::lock_guard<std::mutex> l(queueMutex_);if(token!=outstanding_.load()||queue_.size()>=maxEvents)return false;queue_.push_back({token,kind,result});return true;}catch(...){return false;}
    }
    void drainCompletions()noexcept override{
        if(!actions_)return;
        if(scanToken_){
            auto snap=cs_ios_mod_catalog::snapshot();
            if(snap&&snap->generation>scanGeneration_){
                (void)post(scanToken_,CS_IOS_MOD_PAGE_COMPLETED,snap->lastScanComplete?CS_IOS_MOD_PAGE_SCANNED:CS_IOS_MOD_PAGE_FAILED);scanToken_=0;
            }else if(Clock::now()>scanDeadline_){(void)post(scanToken_,CS_IOS_MOD_PAGE_COMPLETED,CS_IOS_MOD_PAGE_FAILED);scanToken_=0;}
        }
        std::deque<Event> events;
        {try{std::lock_guard<std::mutex> l(queueMutex_);events.swap(queue_);}catch(...){return;}}
        for(const auto& e:events){
            if(e.token!=outstanding_.load())continue;
            if(e.kind==CS_IOS_MOD_PAGE_SELECTED_FILES)(void)actions_->didSelectFiles(e.token);
            else if(e.kind==CS_IOS_MOD_PAGE_REQUIRE_CONFIRMATION)(void)actions_->requireTargetConfirmation(e.token);
            else if(actions_->complete(e.token,static_cast<ModCompletion>(e.result)))abandon(e.token);
        }
    }
    bool scanDroppedAtSafePoint(uint64_t op)noexcept override{
        if(!begin(op))return false;
        auto h=hooks();if(h.scanDropped){if(h.scanDropped(op))return true;abandon(op);return false;}
        auto before=cs_ios_mod_catalog::snapshot();if(!before){abandon(op);return false;}
        scanToken_=op;scanGeneration_=before->generation;scanDeadline_=Clock::now()+std::chrono::minutes(5);
        cs_ios_schedule_dropped_mods_scan();return true;
    }
    bool chooseFiles(uint64_t op)noexcept override{
        auto h=hooks();if(!h.chooseFiles||!begin(op))return false;
        if(h.chooseFiles(op))return true;
        abandon(op);return false;
    }
    bool importDiscovered(uint64_t op,ModId id)noexcept override{
        auto h=hooks();cs_ios_mod_catalog::Row r;
        if(!h.importDiscovered||!canImportDiscovered(id)||!row(id,r)||!begin(op))return false;
        if(h.importDiscovered(op,r.sourceID.c_str()))return true;
        abandon(op);return false;
    }
    bool confirmImportTarget(uint64_t op,bool accept)noexcept override{
        auto h=hooks();return h.confirmTarget&&op&&outstanding_.load()==op&&h.confirmTarget(op,accept);
    }
    bool convert(uint64_t op,ModId id)noexcept override{
        auto h=hooks();cs_ios_mod_catalog::Row r;
        if(!h.convertOnce||!canConvert(id)||!row(id,r)||!begin(op))return false;
        if(h.convertOnce(op,r.sourceID.c_str(),r.installedID.c_str()))return true;
        abandon(op);return false;
    }
    bool changeOverlay(uint64_t op,ModId id,ModAction action)noexcept override{
        if(!begin(op))return false;
        try{
            // Actual preference commit can fsync/rename; never perform it on
            // the guest dialog callback. Its cold-launch overlay policy is
            // authoritative, so no visible 'active' claim until that snapshot.
            std::thread([this,op,id,action]{const bool ok=cs_ios_mod_catalog::change(id,action);(void)post(op,CS_IOS_MOD_PAGE_COMPLETED,ok?CS_IOS_MOD_PAGE_QUEUED_RELOAD:CS_IOS_MOD_PAGE_FAILED);}).detach();return true;
        }catch(...){abandon(op);return false;}
    }
};
std::mutex registrationMutex;
std::atomic<Provider*> live{nullptr};
}
extern "C" bool cs_ios_mod_page_register_backend(const CSIOSModPageBackendHooks* h){
    if(!h||(!h->chooseFiles&&!h->importDiscovered&&!h->convertOnce&&!h->scanDropped)||
       ((h->chooseFiles||h->importDiscovered)&&!h->confirmTarget))return false;
    try{std::lock_guard<std::mutex> l(backendMutex);if(haveHooks)return false;installedHooks=*h;haveHooks=true;return true;}catch(...){return false;}
}
extern "C" bool cs_ios_mod_page_post_event(uint64_t op,unsigned event,unsigned result){auto p=live.load(std::memory_order_acquire);return p&&p->post(op,event,result);}
extern "C" bool cs_ios_register_native_mods_page(){
    try{
        std::lock_guard<std::mutex> lock(registrationMutex);if(live.load()||!cs_ios_mod_catalog::snapshot())return false;
        auto p=std::make_unique<Provider>();auto gate=std::make_unique<TitlePageGate>();auto actions=std::make_unique<TitleModActions>(*p,*gate);p->attach(*actions);
        if(!registerNativeModsPage(*actions,*p))return false;
        // Process-life objects retained intentionally: the native dialog hook
        // table and asynchronous scanner callbacks can remain installed until exit.
        live.store(p.release(),std::memory_order_release);(void)gate.release();(void)actions.release();return true;
    }catch(...){return false;}
}
extern "C" void cs_ios_mod_page_drain_on_owner(){auto p=live.load(std::memory_order_acquire);if(p)p->drainCompletions();}
