// Original bounded helper used by the real iOS native save HLE. It does not
// inspect, synthesize, restore, or decode any game save data.
#pragma once
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <unistd.h>

namespace cs_native_save {
inline bool flushDurable(FILE* f) noexcept {
    if(!f||std::fflush(f)!=0)return false;
    const int fd=fileno(f);if(fd<0)return false;
    while(fsync(fd)!=0){if(errno!=EINTR)return false;}return true;
}
inline void syncParentBestEffort(const std::string& p) noexcept {
    try {
        auto slash=p.rfind('/');if(slash==std::string::npos)return;
        int dir=open(p.substr(0,slash).c_str(),O_RDONLY|O_DIRECTORY);
        if(dir>=0){(void)fsync(dir);close(dir);}
    } catch(...) {}

}
inline bool exactTemporaryPath(const std::string& target,const std::string& part) noexcept {
    // Actual upstream prepare_temp uses "<final>.part<counter>".
    const auto begin=target.size();
    if(target.empty()||part.size()<=begin+5||part.compare(0,begin,target)!=0||part.compare(begin,5,".part")!=0)return false;
    for(size_t i=begin+5;i<part.size();++i)if(part[i]<'0'||part[i]>'9')return false;
    return true;
}
// Only the normal guest close is allowed to commit the native file. A host
// lifecycle background callback may wait or flush, never rename an unfinished
// guest save. Existing complete destination remains intact on pre-rename failure.
inline bool closeCommit(FILE* f,const std::string& part,const std::string& target,bool failed) noexcept {
    const bool valid=exactTemporaryPath(target,part);
    bool ok=valid&&!failed&&flushDurable(f);
    if(!f||std::fclose(f)!=0)ok=false;
    if(ok&&std::rename(part.c_str(),target.c_str())==0){syncParentBestEffort(target);return true;}
    if(valid)(void)unlink(part.c_str());
    return false;
}
inline bool closeFile(FILE* f,bool writable,bool failed) noexcept {
    bool ok=f&&!failed&&(!writable||flushDurable(f));
    if(!f||std::fclose(f)!=0)ok=false;
    return ok;
}
}
