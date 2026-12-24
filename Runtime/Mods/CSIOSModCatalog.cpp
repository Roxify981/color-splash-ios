#include "CSIOSModCatalog.hpp"
#include "CSIOSContentMods.hpp"
#include "CSIOSModCompatibility.h"
#include "CSAutoModPolicy.hpp"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <fcntl.h>
#include <stdlib.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <unistd.h>

namespace cs_ios_mod_catalog {
namespace {
namespace fs=std::filesystem;
using namespace colorsplash;
using namespace csios;
struct Item {
    PreparedModSource source;
    ModId id;
};
struct Catalog {
    fs::path prefsPath,packsRoot;
    ModTarget target;
    ModPreferences prefs;
    bool started=false;
    uint64_t scan=0,generation=0;
    bool collecting=false,broken=false,lastComplete=false;
    std::vector<Item> pending,items;
    std::map<std::string,ModId> ids;
    std::map<std::string,ModPack> liveBySource;
    ModId nextID=0;
};
std::mutex mu;
std::unique_ptr<Catalog> catalog;
std::shared_ptr<const Snapshot> publishedCatalog;
constexpr size_t maxRows=32,maxPersistent=4096;
bool validSource(const std::string& id){return id.rfind("source-",0)==0&&modHex(id.substr(7),48);}
bool validPack(const std::string& id){return id.rfind("pack-",0)==0&&modHex(id.substr(5),48);}
bool contains(const std::vector<std::string>& v,const std::string& id){return std::find(v.begin(),v.end(),id)!=v.end();}
bool readPrefs(const fs::path& p,ModPreferences& prefs){
    if(!fs::exists(p))return fs::symlink_status(p).type()==fs::file_type::not_found;
    if(fs::symlink_status(p).type()!=fs::file_type::regular||fs::hard_link_count(p)!=1||fs::file_size(p)>512*1024)return false;
    std::ifstream in(p);std::string line;if(!std::getline(in,line)||line!="CSMODPREFS1")return false;
    while(std::getline(in,line)){
        if(line.size()!=57||line[1]!=' ')return false;
        std::string id=line.substr(2);if(!validSource(id))return false;
        auto* list=line[0]=='D'?&prefs.disabledSourceIDs:line[0]=='P'?&prefs.lowToHighPriority:nullptr;
        if(!list||list->size()>=maxPersistent||contains(*list,id))return false;
        list->push_back(id);
    }
    return in.eof()&&!in.bad();
}
bool writeAll(int fd,const std::string& value){
    size_t at=0;while(at<value.size()){ssize_t n=write(fd,value.data()+at,value.size()-at);if(n<0&&errno==EINTR)continue;if(n<=0)return false;at+=size_t(n);}return true;
}
bool savePrefs(const fs::path& p,const ModPreferences& prefs){
    std::string text="CSMODPREFS1\n";
    for(const auto& s:prefs.disabledSourceIDs)text+="D "+s+"\n";
    for(const auto& s:prefs.lowToHighPriority)text+="P "+s+"\n";
    std::string tmp=(p.parent_path()/".mod-prefs-XXXXXX").string();std::vector<char> name(tmp.begin(),tmp.end());name.push_back(0);
    int fd=mkstemp(name.data());if(fd<0)return false;
    bool success=writeAll(fd,text)&&fsync(fd)==0;
    if(close(fd)!=0)success=false;
    if(success&&rename(name.data(),p.c_str())==0){
        // File content and replacement have committed. Directory sync is best
        // effort where supported by the platform, not a false rollback claim.
        int d=open(p.parent_path().c_str(),O_RDONLY);
        if(d>=0){(void)fsync(d);close(d);}
        return true;
    }
    unlink(name.data());return false;
}
void sortItems(Catalog& c){
    auto rank=[&](const std::string& id){auto i=std::find(c.prefs.lowToHighPriority.begin(),c.prefs.lowToHighPriority.end(),id);return size_t(i-c.prefs.lowToHighPriority.begin());};
    std::sort(c.items.begin(),c.items.end(),[&](const Item& a,const Item& b){const auto& x=a.source.sourceID;const auto& y=b.source.sourceID;auto ra=rank(x),rb=rank(y);return ra!=rb?ra<rb:x<y;});
}
void publishCatalog(Catalog& c){
    auto next=std::make_shared<Snapshot>();next->generation=++c.generation;next->lastScanComplete=c.lastComplete;
    sortItems(c);
    auto overlay=cs_ios_content_mods::store();
    auto live=overlay?overlay->snapshot():nullptr;
    std::vector<std::string> desired;
    for(const auto& i:c.items)if(i.source.status==PreparedSourceStatus::readyCompatible&&!contains(c.prefs.disabledSourceIDs,i.source.sourceID))desired.push_back(i.source.pack.id);
    std::vector<std::string> actual;if(live)for(const auto& p:live->active)actual.push_back(p.id);
    for(const auto& i:c.items){
        const auto& src=i.source;Row r;r.id=i.id;r.sourceID=src.sourceID;r.name=src.pack.name;r.installedID=src.pack.id;
        bool disabled=contains(c.prefs.disabledSourceIDs,src.sourceID);
        auto active=c.liveBySource.find(src.sourceID);bool on=active!=c.liveBySource.end();
        r.info.enabled=on;
        r.info.preference=disabled?ModPreference::userDisabled:ModPreference::defaultUse;
        switch(src.status){
            case PreparedSourceStatus::readyCompatible:
                r.info.compatibility=ModCompatibility::ready;
                {
                auto target=std::find(desired.begin(),desired.end(),src.pack.id);
                auto actualAt=on?std::find(actual.begin(),actual.end(),active->second.id):actual.end();
                const bool rankChanged=on&&!disabled&&(target==desired.end()||actualAt==actual.end()||size_t(target-desired.begin())!=size_t(actualAt-actual.begin()));
                r.info.pendingOverlayChange=(on==disabled)||(on&&!disabled&&active->second.id!=src.pack.id)||rankChanged;
                }
                r.info.status=r.info.pendingOverlayChange?ModCatalogStatus::queuedForReload:on?ModCatalogStatus::active:ModCatalogStatus::disabled;
                break;
            case PreparedSourceStatus::preparing:r.info.compatibility=ModCompatibility::missing;r.info.status=ModCatalogStatus::validating;break;
            case PreparedSourceStatus::incompatible:r.info.compatibility=ModCompatibility::incompatible;r.info.status=ModCatalogStatus::needsReview;break;
            case PreparedSourceStatus::ambiguous:r.info.compatibility=ModCompatibility::missing;r.info.status=ModCatalogStatus::needsReview;break;
            case PreparedSourceStatus::failed:r.info.compatibility=ModCompatibility::missing;r.info.status=ModCatalogStatus::failed;break;
        }
        if(on&&src.status!=PreparedSourceStatus::readyCompatible){r.info.pendingOverlayChange=true;r.info.status=ModCatalogStatus::queuedForReload;}
        next->lowToHigh.push_back(std::move(r));
    }
    for(const auto& prior:c.liveBySource){
        if(std::any_of(c.items.begin(),c.items.end(),[&](const Item& i){return i.source.sourceID==prior.first;}))continue;
        Row r;r.id=c.ids.at(prior.first);r.sourceID=prior.first;r.name=prior.second.name;r.installedID=prior.second.id;
        r.info.enabled=true;r.info.pendingOverlayChange=true;r.info.compatibility=ModCompatibility::missing;r.info.status=ModCatalogStatus::queuedForReload;
        if(contains(c.prefs.disabledSourceIDs,prior.first))r.info.preference=ModPreference::userDisabled;
        next->lowToHigh.push_back(std::move(r));
    }
    std::vector<size_t> ready;
    for(size_t i=0;i<next->lowToHigh.size();++i)if(next->lowToHigh[i].info.compatibility==ModCompatibility::ready)ready.push_back(i);
    for(size_t j=0;j<ready.size();++j){auto& r=next->lowToHigh[ready[j]];r.canMoveEarlier=j!=0;r.canMoveLater=j+1<ready.size();}
    std::atomic_store(&publishedCatalog,std::shared_ptr<const Snapshot>(std::move(next)));
}
bool publishBeforeBoot(Catalog& c){
    if(c.started)return true;
    auto overlay=cs_ios_content_mods::store();if(!overlay)return false;
    std::vector<PreparedModSource> sources;for(const auto& i:c.items)sources.push_back(i.source);
    AutoModPolicy policy(c.prefs);auto token=policy.beginScan();auto plan=policy.plan(token,sources,true);
    if(!plan.completeScan)return false;
    auto prepared=overlay->prepare(plan.activeLowToHigh);
    if(!policy.publish(plan,*overlay,prepared).success)return false;
    c.liveBySource.clear();for(const auto& pack:plan.activeLowToHigh){for(const auto& i:c.items)if(i.source.pack.id==pack.id)c.liveBySource.emplace(i.source.sourceID,pack);}
    return true;
}
bool exactModTarget(const std::string& tid,unsigned v){return ((tid=="000500001f600a00"||tid=="000500001f600900")&&v==16u)||(tid=="000500001f600b00"&&v==0u);}
}
bool initialize(const std::string& prefPath,const std::string& packRoot,const ModTarget& title) noexcept{
    try{std::lock_guard<std::mutex> l(mu);if(catalog||!cs_ios_content_mods::store())return false;
        auto c=std::make_unique<Catalog>();c->prefsPath=prefPath;c->packsRoot=fs::canonical(packRoot);c->target=title;c->target.titleID=modLower(title.titleID);
        if(!exactModTarget(c->target.titleID,c->target.version)||!c->prefsPath.is_absolute()||fs::symlink_status(c->prefsPath.parent_path()).type()!=fs::file_type::directory||!readPrefs(c->prefsPath,c->prefs))return false;
        publishCatalog(*c);catalog=std::move(c);return true;
    }catch(...){return false;}
}
void markGuestStarted() noexcept{try{std::lock_guard<std::mutex> lock(mu);if(catalog)catalog->started=true;}catch(...){}}
std::shared_ptr<const Snapshot> snapshot() noexcept{return std::atomic_load(&publishedCatalog);}
ModInfo inspect(ModId id) noexcept{auto s=snapshot();if(s)for(const auto& row:s->lowToHigh)if(row.id==id)return row.info;return {};}
bool change(ModId id,ModAction action) noexcept{
    try{
        std::lock_guard<std::mutex> l(mu);if(!catalog||!id)return false;auto& c=*catalog;
        auto i=std::find_if(c.items.begin(),c.items.end(),[&](const Item& x){return x.id==id;});
        std::string source;
        if(i==c.items.end()){
            if(action!=ModAction::disable)return false;
            for(const auto& entry:c.liveBySource){auto found=c.ids.find(entry.first);if(found!=c.ids.end()&&found->second==id){source=entry.first;break;}}
            if(source.empty())return false;
        }else source=i->source.sourceID;
        auto prefs=c.prefs;
        if(action==ModAction::enable||action==ModAction::disable){
            if(action==ModAction::enable&&(i==c.items.end()||i->source.status!=PreparedSourceStatus::readyCompatible))return false;
            auto& off=prefs.disabledSourceIDs;auto at=std::find(off.begin(),off.end(),source);
            if(action==ModAction::enable&&at!=off.end())off.erase(at);
            if(action==ModAction::disable&&at==off.end()){if(off.size()>=maxPersistent)return false;off.push_back(source);}
        }else if(action==ModAction::moveEarlier||action==ModAction::moveLater){
            if(i==c.items.end()||i->source.status!=PreparedSourceStatus::readyCompatible)return false;
            std::vector<std::string> current;
            for(const auto& item:c.items)if(item.source.status==PreparedSourceStatus::readyCompatible)current.push_back(item.source.sourceID);
            auto at=std::find(current.begin(),current.end(),source);if(at==current.end())return false;
            if(action==ModAction::moveEarlier){if(at==current.begin())return false;std::iter_swap(at,at-1);}
            else{if(at+1==current.end())return false;std::iter_swap(at,at+1);}
            for(const auto& saved:prefs.lowToHighPriority)if(!contains(current,saved))current.push_back(saved);
            if(current.size()>maxPersistent)return false;
            prefs.lowToHighPriority=std::move(current);
        }else return false;
        if(!savePrefs(c.prefsPath,prefs))return false;
        c.prefs=std::move(prefs);
        const bool ok=publishBeforeBoot(c);publishCatalog(c);return ok;
    }catch(...){return false;}
}
}

extern "C" uint64_t cs_ios_mod_begin_scan(void){
    using namespace cs_ios_mod_catalog;
    try{std::lock_guard<std::mutex> l(mu);if(!catalog||catalog->collecting||catalog->scan==UINT64_MAX)return 0;
        auto& c=*catalog;c.collecting=true;c.broken=false;c.pending.clear();return ++c.scan;
    }catch(...){return 0;}
}
extern "C" bool cs_ios_mod_add_scan_item(uint64_t scan,const char* id,const char* name,const char* installed,const char* digest,unsigned status){
    using namespace cs_ios_mod_catalog;using namespace colorsplash;
    try{std::lock_guard<std::mutex> l(mu);if(!catalog||!scan||catalog->scan!=scan||!catalog->collecting)return false;
        auto& c=*catalog;auto reject=[&]{c.broken=true;return false;};
        if(!id||!name||status>CS_IOS_SCAN_FAILED||c.pending.size()>=maxRows||!validSource(id)||!*name||std::string(name).size()>512)return reject();
        if(std::any_of(c.pending.begin(),c.pending.end(),[&](const Item& i){return i.source.sourceID==id;}))return reject();
        PreparedModSource src;src.sourceID=id;src.pack.name=name;src.pack.targetTitleID=c.target.titleID;src.pack.targetVersion=c.target.version;
        switch(status){
            case CS_IOS_SCAN_READY: {
                if(!installed||!digest||!validPack(installed)||!modHex(digest,64))return reject();
                auto content=(c.packsRoot/installed/"content").string();
                if(cs_ios_assess_content_pack(content.c_str(),c.target.titleID.c_str(),c.target.version,nullptr,0)!=CS_IOS_MOD_COMPATIBLE)return reject();
                src.pack.id=installed;src.pack.contentSHA256=digest;src.status=PreparedSourceStatus::readyCompatible;break;
            }
            case CS_IOS_SCAN_PREPARING:src.status=PreparedSourceStatus::preparing;break;
            case CS_IOS_SCAN_INCOMPATIBLE:src.status=PreparedSourceStatus::incompatible;break;
            case CS_IOS_SCAN_AMBIGUOUS:src.status=PreparedSourceStatus::ambiguous;break;
            default:src.status=PreparedSourceStatus::failed;break;
        }
        auto i=c.ids.find(id);if(i==c.ids.end()){if(c.ids.size()>=maxPersistent||c.nextID==UINT64_MAX)return reject();i=c.ids.emplace(id,++c.nextID).first;}
        c.pending.push_back({std::move(src),i->second});return true;
    }catch(...){return false;}
}
extern "C" bool cs_ios_mod_finish_scan(uint64_t scan,bool complete){
    using namespace cs_ios_mod_catalog;
    try{std::lock_guard<std::mutex> l(mu);if(!catalog||!scan||catalog->scan!=scan||!catalog->collecting)return false;
        auto& c=*catalog;c.collecting=false;
        if(!complete||c.broken){c.pending.clear();c.lastComplete=false;publishCatalog(c);return false;}
        c.items=std::move(c.pending);c.pending.clear();c.lastComplete=true;
        const bool applied=publishBeforeBoot(c);publishCatalog(c);return applied;
    }catch(...){return false;}
}
extern "C" bool cs_ios_mod_opted_out(const char* id){
    using namespace cs_ios_mod_catalog;
    try{std::lock_guard<std::mutex> l(mu);return !catalog||!id||!validSource(id)||contains(catalog->prefs.disabledSourceIDs,id);}catch(...){return true;}
}

extern "C" bool cs_ios_mod_source_ready(const char* id){
    using namespace cs_ios_mod_catalog;
    try{if(!id||!validSource(id))return false;auto s=snapshot();if(!s)return false;
        return std::any_of(s->lowToHigh.begin(),s->lowToHigh.end(),[&](const Row& r){
            return r.sourceID==id&&!r.installedID.empty()&&r.info.compatibility==csios::ModCompatibility::ready;
        });
    }catch(...){return false;}
}
