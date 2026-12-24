#ifndef CS_AUTO_MOD_POLICY_HPP
#define CS_AUTO_MOD_POLICY_HPP
#include "CSModOverlay.hpp"

namespace colorsplash {
// Host supplies a stable sourceID independent of current bytes/installed UUID
// (e.g. persistent SHA256 of candidate locator). This is separate from digest.
// Persist preference state as app-private settings after explicit changes.
struct ModPreferences {
    std::vector<std::string> lowToHighPriority;
    std::vector<std::string> disabledSourceIDs;
};
enum class PreparedSourceStatus { readyCompatible, preparing, incompatible, ambiguous, failed };
struct PreparedModSource {
    std::string sourceID;
    ModPack pack;
    PreparedSourceStatus status;
};
struct ModAutoPlan {
    std::uint64_t scan, preferenceEpoch;
    std::vector<ModPack> activeLowToHigh;
    std::vector<std::string> skippedOrAmbiguous;
    std::vector<std::string> disabled;
    bool completeScan;
};
class AutoModPolicy final {
    mutable std::mutex mutex_;
    ModPreferences pref_;
    std::uint64_t scan_=0, epoch_=0;
    static void validateIDs(const std::vector<std::string> &ids) {
        if(ids.size()>4096) throw std::invalid_argument("too many mod preferences");
        std::unordered_set<std::string> seen; for(const auto &s:ids) if(!validModID(s)||!seen.insert(s).second) throw std::invalid_argument("invalid or duplicate mod source ID");
    }
public:
    explicit AutoModPolicy(ModPreferences state={}) : pref_(std::move(state)) { validateIDs(pref_.lowToHighPriority);validateIDs(pref_.disabledSourceIDs); }
    std::uint64_t beginScan() { std::lock_guard<std::mutex> lk(mutex_);return ++scan_; }
    ModPreferences preferences() const { std::lock_guard<std::mutex> lk(mutex_);return pref_; }
    bool setEnabled(const std::string &sourceID,bool enabled) {
        if(!validModID(sourceID)) return false;
        std::lock_guard<std::mutex> lk(mutex_);auto &v=pref_.disabledSourceIDs;auto i=std::find(v.begin(),v.end(),sourceID);
        if(enabled && i!=v.end()) {v.erase(i);++epoch_;}
        else if(!enabled && i==v.end()) {if(v.size()>=4096)return false;v.push_back(sourceID);++epoch_;}
        return true;
    }
    bool setLowToHighPriority(const std::vector<std::string> &order) {
        try{validateIDs(order);}catch(...){return false;}
        std::lock_guard<std::mutex> lk(mutex_);if(pref_.lowToHighPriority!=order){pref_.lowToHighPriority=order;++epoch_;}return true;
    }
    // Discovery/validation/approved conversion must have completed before
    // readyCompatible. No title ID entry or per-pack import click required for
    // compatible drops. Unknown declared revision must be marked as such by
    // importer and must never override a known mismatch.
    ModAutoPlan plan(std::uint64_t token,const std::vector<PreparedModSource> &sources,bool completeScan=true) const {
        std::lock_guard<std::mutex> lk(mutex_);ModAutoPlan result{token,epoch_,{},{},{},completeScan && token==scan_};
        if(!result.completeScan) return result; // don't drop active packs on partial/stale scans
        for(const auto &s:sources) if(s.status==PreparedSourceStatus::preparing && std::find(pref_.disabledSourceIDs.begin(),pref_.disabledSourceIDs.end(),s.sourceID)==pref_.disabledSourceIDs.end()) { result.completeScan=false; return result; } // hold prior set while a relevant new/revised source stages
        std::unordered_map<std::string,unsigned> count, packCount;
        for(const auto &s:sources) {++count[s.sourceID]; if(s.status==PreparedSourceStatus::readyCompatible)++packCount[s.pack.id];}
        std::unordered_map<std::string,const PreparedModSource*> eligible;
        for(const auto &s:sources) {
            const auto &id=s.sourceID;
            if(!validModID(id)||count[id]!=1||s.status!=PreparedSourceStatus::readyCompatible||packCount[s.pack.id]!=1||!validModID(s.pack.id)) {result.skippedOrAmbiguous.push_back(id);continue;}
            if(std::find(pref_.disabledSourceIDs.begin(),pref_.disabledSourceIDs.end(),id)!=pref_.disabledSourceIDs.end()) {result.disabled.push_back(id);continue;}
            eligible[id]=&s;
        }
        auto add=[&](const std::string &id) {auto i=eligible.find(id);if(i==eligible.end())return;auto p=i->second->pack;p.enabled=true;result.activeLowToHigh.push_back(std::move(p));eligible.erase(i);};
        // Persisted order first, then deterministic lexical source ID for new
        // packs. Explicit reorder controls can include all current source IDs.
        for(const auto &id:pref_.lowToHighPriority) add(id);
        std::vector<std::string> rest; for(const auto &e:eligible)rest.push_back(e.first);std::sort(rest.begin(),rest.end());for(const auto &id:rest)add(id);
        return result;
    }
    bool current(const ModAutoPlan &p) const {std::lock_guard<std::mutex> lk(mutex_);return p.completeScan&&p.scan==scan_&&p.preferenceEpoch==epoch_;}
    // Commit only after the engine reaches its genuine safe resource reload.
    // Synchronizes with disable/reorder and new scans, superseding queued work.
    ModActivation publish(const ModAutoPlan &p,ModOverlay &overlay,const ModOverlay::PreparedActivation &ready) {
        std::lock_guard<std::mutex> lk(mutex_);
        if(!p.completeScan||p.scan!=scan_||p.preferenceEpoch!=epoch_)return {false,"mod preference/scan changed; discard queued activation",{},overlay.snapshot()->active.size()};
        if(!ready.status.success)return ready.status;
        if(!ready.next||ready.next->active.size()!=p.activeLowToHigh.size())return {false,"prepared mod set does not match plan",{},overlay.snapshot()->active.size()};
        for(std::size_t i=0;i<p.activeLowToHigh.size();++i)if(ready.next->active[i].id!=p.activeLowToHigh[i].id||ready.next->active[i].contentSHA256!=p.activeLowToHigh[i].contentSHA256)return {false,"prepared mod set does not match plan",{},overlay.snapshot()->active.size()};
        return overlay.publish(ready);
    }
};
} // namespace colorsplash
#endif
