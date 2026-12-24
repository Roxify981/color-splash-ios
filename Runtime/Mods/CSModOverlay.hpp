#ifndef CS_MOD_OVERLAY_HPP
#define CS_MOD_OVERLAY_HPP
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace colorsplash {
namespace modfs = std::filesystem;
// Original data-only overlay index. The host importer alone owns staging and
// publication. Installed directories are immutable, private, and never the
// baseline bundle or a code/patch source. No code loading or file writes here.
struct ModPack {
    std::string id, name, targetTitleID, contentSHA256;
    std::optional<unsigned> targetVersion;
    bool revisionUnverifiedApproved = false;
    bool enabled = false;
};
struct ModTarget { std::string titleID; unsigned version; };
struct ModLimits {
    std::size_t maxPacks = 32, maxEntriesPerPack = 100000, maxDepth = 64, maxTotalEntries = 250000;
    std::uintmax_t maxBytesPerPack = 8ull * 1024 * 1024 * 1024;
    std::uintmax_t maxFileBytes = 512ull * 1024 * 1024;
};
inline std::string modLower(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c + 'a' - 'A'); return s; }
inline bool modHex(const std::string &s, std::size_t n) {
    return s.size() == n && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}
inline bool supportedColorSplashTitle(const std::string &tid) {
    auto t = modLower(tid); return t == "000500001f600a00" || t == "000500001f600b00" || t == "000500001f600900";
}
inline bool validModID(const std::string &id) {
    if (id.empty() || id.size() > 64) return false;
    auto alnum = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    return alnum(id.front()) && std::all_of(id.begin(), id.end(), [&](char c) { return alnum(c) || c == '-' || c == '_'; });
}
inline bool validModRelative(const std::string &rel, bool allowEmpty = false) {
    if (rel.empty()) return allowEmpty;
    if (rel.size() > 2048 || rel.front() == '/' || rel.back() == '/') return false;
    for (unsigned char c : rel) if (c < 32 || c > 126 || c == '\\' || c == ':') return false;
    for (std::size_t i=0; i<rel.size();) {
        auto j = rel.find('/', i); if (j == std::string::npos) j = rel.size();
        auto x = rel.substr(i,j-i); auto lower = modLower(x);
        if (x.empty() || x.size() > 255 || x.front() == '.' || x.front() == ' ' || x.back() == '.' || x.back() == ' ' || lower == "..") return false;
        i=j+1;
    }
    return true;
}
inline bool blockedModFileName(std::string file) {
    file = modLower(std::move(file));
    if (file == "rules.txt" || file == "patches.txt") return true;
    static const std::unordered_set<std::string> disallowed = {
        "asm","patch","rpx","rpl","elf","wps","exe","dll","dylib","so","o","a","wasm","js","lua","py","sh","bat","cmd","ps1","jar","apk","ipa","ips","bps","xdelta","cht","metal","spv","glsl","vsh","fsh"};
    for (auto i=file.find('.'); i!=std::string::npos;) {
        auto j=file.find('.',i+1); if (disallowed.count(file.substr(i+1,j==std::string::npos ? j : j-i-1))) return true; i=j;
    }
    return false;
}
inline bool blockedModMagic(const std::vector<std::uint8_t> &p) {
    auto has=[&](std::initializer_list<std::uint8_t> v) { return p.size()>=v.size() && std::equal(v.begin(),v.end(),p.begin()); };
    return has({0x7f,'E','L','F'}) || has({'M','Z'}) || has({0,'a','s','m'}) || has({'#','!'}) ||
           has({0xcf,0xfa,0xed,0xfe}) || has({0xce,0xfa,0xed,0xfe}) || has({0xfe,0xed,0xfa,0xcf}) || has({0xfe,0xed,0xfa,0xce}) ||
           has({0xca,0xfe,0xba,0xbe}) || has({0xca,0xfe,0xba,0xbf}) || has({0xbe,0xba,0xfe,0xca}) || has({0xbf,0xba,0xfe,0xca});
}
struct ModEntry {
    std::string displayName;
    modfs::path host;
    bool directory = false;
};
class ModOverlayState final {
public:
    std::uint64_t generation = 0;
    std::string contentSignature; // low->high active pack identities/digests; not a filename
    std::vector<ModPack> active;
    std::unordered_map<std::string, ModEntry> entries;
    std::unordered_map<std::string, std::vector<ModEntry>> children;
    std::optional<ModEntry> lookup(const std::string &rel) const {
        if (!validModRelative(rel)) return {};
        auto i=entries.find(modLower(rel)); if(i==entries.end()) return {}; return i->second;
    }
    std::optional<modfs::path> file(const std::string &rel) const {
        auto got=lookup(rel); if (!got || got->directory) return {}; return got->host;
    }
    std::optional<modfs::path> directory(const std::string &rel) const {
        auto got=lookup(rel); if (!got || !got->directory) return {}; return got->host;
    }
    std::vector<ModEntry> directoryEntries(const std::string &rel) const {
        if (!validModRelative(rel,true)) return {};
        auto i=children.find(modLower(rel)); if(i==children.end()) return {}; return i->second;
    }
};
struct ModActivation { bool success; std::string reason; std::string packID; std::size_t activeCount; };
class ModOverlay final {
    modfs::path root_;
    ModTarget target_;
    ModLimits limits_;
    std::mutex activation_;
    std::shared_ptr<const ModOverlayState> state_;
    static std::string parentKey(const std::string &key) {
        auto slash=key.find_last_of('/'); return slash==std::string::npos ? "" : key.substr(0,slash);
    }
    static bool ordinaryDir(const modfs::path &p) { return modfs::symlink_status(p).type() == modfs::file_type::directory; }
    static bool under(const modfs::path &base,const modfs::path &p) {
        auto b=base.begin(), i=p.begin(); for (;b!=base.end();++b,++i) if(i==p.end()||*b!=*i)return false; return i!=p.end();
    }
    static std::vector<std::uint8_t> head(const modfs::path &file) {
        std::ifstream in(file,std::ios::binary); if(!in) throw std::runtime_error("unreadable installed resource");
        std::vector<std::uint8_t> b(16); in.read(reinterpret_cast<char*>(b.data()),std::streamsize(b.size()));
        if(in.bad() || (in.fail() && !in.eof())) throw std::runtime_error("resource read failed");
        b.resize(static_cast<std::size_t>(in.gcount())); return b;
    }
    void indexPack(const ModPack &pack, ModOverlayState &next) const {
        if (!validModID(pack.id) || !modHex(pack.contentSHA256,64) || pack.name.empty() || pack.name.size()>512) throw std::runtime_error("invalid installed pack descriptor");
        if (modLower(pack.targetTitleID)!=target_.titleID) throw std::runtime_error("wrong full game title ID / region");
        if (pack.targetVersion && *pack.targetVersion!=target_.version) throw std::runtime_error("wrong game revision");
        if (!pack.targetVersion && !pack.revisionUnverifiedApproved) throw std::runtime_error("revision unverified: explicit compatibility acknowledgment required");
        auto folder=root_/pack.id, content=folder/"content";
        if (!ordinaryDir(folder)||!ordinaryDir(content)) throw std::runtime_error("pack content missing or linked");
        content=modfs::canonical(content);
        if (!under(root_,content)) throw std::runtime_error("invalid pack root");
        std::unordered_set<std::string> seen;
        std::size_t count=0, files=0; std::uintmax_t bytes=0;
        for(auto i=modfs::recursive_directory_iterator(content); i!=modfs::recursive_directory_iterator();++i) {
            if(++count>limits_.maxEntriesPerPack || std::size_t(i.depth()+1)>limits_.maxDepth) throw std::runtime_error("pack entries/depth limit exceeded");
            const auto p=i->path(); auto relative=p.lexically_relative(content).generic_string(); auto key=modLower(relative);
            if(!validModRelative(relative)||!seen.insert(key).second) throw std::runtime_error("invalid path or case-insensitive collision");
            auto type=i->symlink_status().type(); const bool dir=type==modfs::file_type::directory;
            if(!dir && type!=modfs::file_type::regular) throw std::runtime_error("linked or special file not accepted");
            if(!dir) {
                if(modfs::hard_link_count(p)!=1 || blockedModFileName(p.filename().string())) throw std::runtime_error("linked or executable/patch resource not accepted");
                auto n=modfs::file_size(p); if(n>limits_.maxFileBytes || n>limits_.maxBytesPerPack-bytes) throw std::runtime_error("pack byte limit exceeded");
                bytes+=n; ++files; if(blockedModMagic(head(p))) throw std::runtime_error("executable resource not accepted");
            }
            auto previous=next.entries.find(key);
            if(previous!=next.entries.end() && previous->second.directory!=dir) throw std::runtime_error("file/directory collision across enabled packs");
            if(previous==next.entries.end() && next.entries.size()>=limits_.maxTotalEntries) throw std::runtime_error("total overlay index limit exceeded");
            next.entries[key]={p.filename().string(),p,dir}; // later enabled content pack wins
        }
        if(!files) throw std::runtime_error("empty pack content");
        next.active.push_back(pack);
        next.contentSignature += '|'+pack.id+':'+pack.contentSHA256;
    }
public:
    explicit ModOverlay(modfs::path packsRoot, ModTarget target, ModLimits limits = {}) : target_(std::move(target)), limits_(limits) {
        if(!ordinaryDir(packsRoot)) throw std::invalid_argument("installed packs root must be an ordinary app-private directory");
        root_=modfs::canonical(packsRoot); target_.titleID=modLower(target_.titleID);
        if(root_==root_.root_path()||!supportedColorSplashTitle(target_.titleID)) throw std::invalid_argument("invalid full title ID or packs root");
        auto s=std::make_shared<ModOverlayState>(); s->contentSignature=target_.titleID+':'+std::to_string(target_.version); state_=s;
    }
    // Retained snapshots expose immutable lookup data. The importer must not
    // remove pack files while a retained snapshot/open file handle uses them.
    std::shared_ptr<const ModOverlayState> snapshot() const { return std::atomic_load(&state_); }
    struct PreparedActivation {
        ModActivation status;
        std::uint64_t expectedGeneration = 0;
        std::shared_ptr<const ModOverlayState> next;
        const ModOverlay *owner = nullptr;
    };
    // Prepare immutable index off the guest/render thread without publishing.
    PreparedActivation prepare(const std::vector<ModPack> &lowToHigh) const {
        auto prior=snapshot(); std::string at;
        try {
            if(lowToHigh.size()>limits_.maxPacks) throw std::runtime_error("too many pack descriptors");
            auto next=std::make_shared<ModOverlayState>(); next->generation=prior->generation+1; next->contentSignature=target_.titleID+':'+std::to_string(target_.version);
            std::unordered_set<std::string> ids;
            for(const auto &p:lowToHigh) {
                at=validModID(p.id)?p.id:""; if(!validModID(p.id)||!ids.insert(p.id).second) throw std::runtime_error("invalid or repeated pack ID");
                if(p.enabled) indexPack(p,*next);
            }
            for(const auto &p:next->entries) next->children[parentKey(p.first)].push_back(p.second);
            for(auto &p:next->children) std::sort(p.second.begin(),p.second.end(),[](const auto &a,const auto &b) { return modLower(a.displayName)<modLower(b.displayName); });
            const auto count=next->active.size(); return {{true,"",{},count},prior->generation,std::move(next),this};
        } catch(const std::exception &e) { return {{false,e.what(),at,prior->active.size()},prior->generation,{},this}; }
    }
    // Fast publish at the actual safe resource-reload boundary. Caller must
    // also verify active user preferences/scan token against the prepared plan.
    ModActivation publish(const PreparedActivation &plan) {
        if(!plan.status.success) return plan.status;
        std::lock_guard<std::mutex> lk(activation_); auto prior=snapshot();
        if(plan.owner!=this||!plan.next||plan.expectedGeneration!=prior->generation) return {false,"stale prepared overlay",{},prior->active.size()};
        if(plan.next->contentSignature==prior->contentSignature) return {true,"unchanged",{},prior->active.size()};
        std::atomic_store(&state_,plan.next); return plan.status;
    }
    // Convenience for single-owner tests; production uses prepare then publish.
    ModActivation activate(const std::vector<ModPack> &lowToHigh) { return publish(prepare(lowToHigh)); }

};
} // namespace colorsplash
#endif
