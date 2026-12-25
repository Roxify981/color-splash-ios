#pragma once
#include <cstddef>
#include <mutex>
#include <string>
#include <unordered_map>

namespace cs_immutable_content {
inline bool canonicalRelative(const std::string& rel) {
    if(rel.empty()||rel.front()=='/'||rel.back()=='/') return false;
    std::size_t i=0;
    while(i<rel.size()) {
        auto j=rel.find('/',i);
        if(j==std::string::npos)j=rel.size();
        const auto n=j-i;
        if(!n||(n==1&&rel[i]=='.')||(n==2&&rel[i]=='.'&&rel[i+1]=='.'))return false;
        i=j+1;
    }
    return true;
}
// Process-local, positive-only cache for the sealed iOS bundle's base content.
// Caller must perform mod precedence lookup first, and must not use this cache
// for saves, writable mounts, code, user mod paths or negative lookups.
class PathCache {
public:
    explicit PathCache(std::size_t capacity=4096):capacity_(capacity){}
    std::string find(const std::string& exact) const {
        std::lock_guard<std::mutex> lock(mu_);
        const auto it=paths_.find(exact);
        return it==paths_.end()?std::string{}:it->second;
    }
    void remember(const std::string& exact,const std::string& resolved) {
        // Avoid unbounded allocations from long paths or repeated misses.
        if(exact.empty()||resolved.empty()||exact.size()>1024||resolved.size()>1024)return;
        std::lock_guard<std::mutex> lock(mu_);
        if(paths_.size()<capacity_) paths_.emplace(exact,resolved);
    }
    std::size_t size() const {
        std::lock_guard<std::mutex> lock(mu_);
        return paths_.size();
    }
private:
    const std::size_t capacity_;
    mutable std::mutex mu_;
    std::unordered_map<std::string,std::string> paths_;
};
}
