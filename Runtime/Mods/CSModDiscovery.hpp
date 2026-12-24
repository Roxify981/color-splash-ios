#ifndef CS_MOD_DISCOVERY_HPP
#define CS_MOD_DISCOVERY_HPP
#include "CSModOverlay.hpp"
#include <map>

namespace colorsplash {
// Read-only candidate discovery strictly inside the app Documents mod scope.
// Never mounts archives, follows links, executes content or automatically
// installs/enables anything. The host stager validates/copies one chosen pack.
enum class ModCandidateKind { folder, zip, rar, sevenZip };
struct ModCandidate {
    ModCandidateKind kind;
    modfs::path sourceWithinScope; // pack root or archive file, not external path
    modfs::path contentWithinScope; // folders only: explicit content directory
    std::optional<std::string> observedTitleID; // if a conventional title ID is present
    bool titleMismatch = false;
    std::string identityLocator; // stable locator for host persistence; not a filename or digest
};
struct ModDiscoveryLimits { std::size_t maxEntries=100000,maxDepth=64,maxCandidates=512; };
struct ModDiscoveryResult { std::vector<ModCandidate> candidates; std::size_t visited=0,skippedLinks=0,ambiguous=0; bool complete=true; std::string issue; };
inline std::optional<std::string> titleIDFromPath(const modfs::path &withinScope) {
    std::optional<std::string> result;
    for(const auto &part:withinScope) {
        auto s=modLower(part.string());
        if(s.rfind("000500",0)==0 && modHex(s,16)) result=s;
    }
    return result;
}
inline ModDiscoveryResult discoverModCandidates(const modfs::path &documentsRoot,const ModTarget &target,ModDiscoveryLimits limits={}) {
    ModDiscoveryResult out;
    try {
        if(!supportedColorSplashTitle(target.titleID)||modfs::symlink_status(documentsRoot).type()!=modfs::file_type::directory) throw std::invalid_argument("invalid mod discovery root or title");
        const auto root=modfs::canonical(documentsRoot);
        if(root==root.root_path()) throw std::invalid_argument("invalid app scope");
        // A folder can have at most one spelling of content. On a case-sensitive
        // source, two such children are ambiguous and must not be imported.
        std::map<modfs::path, std::vector<modfs::path>> dirs;
        std::vector<ModCandidate> archives;
        auto create=[&](ModCandidateKind kind,const modfs::path &source,const modfs::path &content) {
            const auto id=titleIDFromPath(source);
            const bool mismatch=id && *id!=modLower(target.titleID);
            return ModCandidate{kind,source,content,id,mismatch,std::to_string(static_cast<unsigned>(kind))+':'+source.generic_string()};
        };
        for(auto it=modfs::recursive_directory_iterator(root);it!=modfs::recursive_directory_iterator();++it) {
            if(++out.visited>limits.maxEntries) { out.complete=false;out.issue="discovery entry limit reached";break; }
            auto p=it->path(), rel=p.lexically_relative(root); auto name=p.filename().string();
            if(std::size_t(it.depth()+1)>limits.maxDepth) { out.complete=false;out.issue="discovery depth limit reached";it.disable_recursion_pending();continue; }
            if(name.empty()||name.front()=='.') { it.disable_recursion_pending();continue; } // hidden stages/metadata
            auto type=it->symlink_status().type();
            if(type==modfs::file_type::symlink) { ++out.skippedLinks;it.disable_recursion_pending();continue; }
            if(type==modfs::file_type::directory) {
                if(modLower(name)=="content") {
                    dirs[rel.parent_path()].push_back(rel);
                    // The content subtree is opaque until staging; nested content
                    // resource folders and archives inside it are not new packs.
                    it.disable_recursion_pending();
                }
            } else if(type==modfs::file_type::regular && modfs::hard_link_count(p)==1) {
                auto ext=modLower(p.extension().string());
                if(ext==".zip"||ext==".rar"||ext==".7z") archives.push_back(create(ext==".zip"?ModCandidateKind::zip:ext==".rar"?ModCandidateKind::rar:ModCandidateKind::sevenZip,rel,{}));
            }
            if(dirs.size()+archives.size()>limits.maxCandidates) { out.complete=false;out.issue="discovery candidate limit reached";break; }
        }
        for(auto &p:dirs) {
            if(p.second.size()!=1) { ++out.ambiguous;continue; }
            out.candidates.push_back(create(ModCandidateKind::folder,p.first,p.second.front()));
        }
        for(auto &a:archives) out.candidates.push_back(std::move(a));
        std::sort(out.candidates.begin(),out.candidates.end(),[](const auto &a,const auto &b){return a.identityLocator<b.identityLocator;});
        if(out.candidates.size()>limits.maxCandidates) out.candidates.resize(limits.maxCandidates);
        // Do not form any full path outside Documents or trust candidate contents.
        // Caller must revalidate on staging to account for user's later edits.
    } catch(const std::exception &e) { out.complete=false;out.issue=e.what();out.candidates.clear(); }
    return out;
}
} // namespace colorsplash
#endif
