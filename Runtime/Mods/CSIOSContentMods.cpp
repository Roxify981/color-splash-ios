#include "CSIOSContentMods.hpp"
#include <mutex>
namespace cs_ios_content_mods {
namespace {
std::shared_ptr<colorsplash::ModOverlay> g_store;
std::mutex g_init;
}
bool initialize(const std::string& root,const colorsplash::ModTarget& title,std::string& err){
    std::lock_guard<std::mutex> lock(g_init);
    if(std::atomic_load(&g_store)){err="Content mod store already initialized for this game session";return false;}
    try{auto s=std::make_shared<colorsplash::ModOverlay>(root,title);std::atomic_store(&g_store,std::move(s));return true;}
    catch(const std::exception& e){err=e.what();return false;}
}
std::shared_ptr<colorsplash::ModOverlay> store(){return std::atomic_load(&g_store);}
std::string file(const std::string& rel){auto s=store();if(!s)return {};auto p=s->snapshot()->file(rel);return p?p->string():std::string();}
std::string directory(const std::string& rel){auto s=store();if(!s)return {};auto p=s->snapshot()->directory(rel);return p?p->string():std::string();}
std::vector<colorsplash::ModEntry> entries(const std::string& rel){auto s=store();return s?s->snapshot()->directoryEntries(rel):std::vector<colorsplash::ModEntry>();}
std::string activeSaveStateKey(){auto s=store();if(!s)return {};auto state=s->snapshot();return state->active.empty()?std::string():"|ios-content:"+state->contentSignature;}
bool writableGuestPath(const std::string& p){
    // Normalize/validate even recovered state strings; never allow traversal into
    // immutable title or another mount. Guest save paths are absolute.
    if(p.empty()||p.front()!='/'||p.find('\\')!=std::string::npos||p.find('\0')!=std::string::npos||p.find(':')!=std::string::npos)return false;
    for(std::size_t i=1;i<=p.size();){auto j=p.find('/',i);if(j==std::string::npos)j=p.size();auto piece=p.substr(i,j-i);if(piece==".."||piece==".")return false;if(j==p.size())break;i=j+1;}
    for(const char* prefix:{"/vol/save","/vol/storage_mlc01"}){std::string root(prefix);if(p==root||p.rfind(root+'/',0)==0)return true;}return false;
}
}
