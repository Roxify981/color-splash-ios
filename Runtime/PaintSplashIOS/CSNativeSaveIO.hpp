// Original bounded helper used by the real iOS native save HLE. It does not
// inspect, synthesize, restore, or decode any game save data.
#pragma once
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <stdlib.h>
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
// The explicit guest SAVEFlushQuota is also a durability boundary. A
// healthy staged writer may still be open when the guest reports success.
// Publish a complete snapshot of the flushed file without closing its handle
// or changing its offset. Never call this from lifecycle/shutdown callbacks.
inline bool checkpointQuota(FILE* f,const std::string& part,const std::string& target,bool failed) noexcept {
    if(!f||failed||!exactTemporaryPath(target,part))return false;
    // Existing guest writes/stdio flushes take the FILE lock. Keep it across
    // the snapshot, retaining original stream state and position.
    struct FileLock{FILE* f;explicit FileLock(FILE* file):f(file){flockfile(f);}~FileLock(){funlockfile(f);}} lock(f);
    int input=-1,output=-1;
    std::string temp;
    bool created=false,published=false;
    try {
        if(!flushDurable(f))return false;
        struct stat live{},source{};
        if(fstat(fileno(f),&live)!=0||!S_ISREG(live.st_mode)||live.st_size<0)return false;
        input=open(part.c_str(),O_RDONLY|O_NOFOLLOW);
        if(input<0)return false;
        bool ok=fstat(input,&source)==0&&S_ISREG(source.st_mode)&&source.st_dev==live.st_dev&&
            source.st_ino==live.st_ino&&source.st_size==live.st_size;
        if(ok){
            // Exclusive sibling with an existing invisible staging suffix.
            // No reuse/unlink of arbitrary pre-existing temporary paths.
            temp=part+".quota.XXXXXX.own";
            output=mkstemps(temp.data(),4);
            created=output>=0;
            ok=created;
        }
        char buf[64*1024];
        off_t remaining=live.st_size;
        while(ok&&remaining>0){
            size_t want=remaining>static_cast<off_t>(sizeof buf)?sizeof buf:static_cast<size_t>(remaining);
            ssize_t n;
            do n=read(input,buf,want);while(n<0&&errno==EINTR);
            if(n<=0){ok=false;break;}
            ssize_t written=0;
            while(written<n){
                ssize_t w;do w=write(output,buf+written,static_cast<size_t>(n-written));while(w<0&&errno==EINTR);
                if(w<=0){ok=false;break;}written+=w;
            }
            remaining-=n;
        }
        if(ok)ok=fchmod(output,live.st_mode&0777)==0;
        if(ok){while(fsync(output)!=0){if(errno!=EINTR){ok=false;break;}}}
        if(output>=0){if(close(output)!=0)ok=false;output=-1;}
        if(input>=0){if(close(input)!=0)ok=false;input=-1;}
        if(ok&&std::rename(temp.c_str(),target.c_str())==0){published=true;syncParentBestEffort(target);}
    }catch(...){}
    if(output>=0)close(output);
    if(input>=0)close(input);
    if(created&&!published)(void)unlink(temp.c_str());
    return published;
}
// Normal guest close commits its final native file. A host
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
