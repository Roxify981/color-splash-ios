#pragma once
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace csios {
// Owner-visible metadata only; event identifiers are constrained, never a path or payload.
// Caller owns serialization. Keeps the most recent 32 KiB across process launches.
inline bool appendSaveTrace(const char* path,const char* event,unsigned state,unsigned action,unsigned value) noexcept {
    if(!path||!event)return false;
    size_t len=0;
    for(;len<48&&event[len];++len){const char c=event[len];if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'))return false;}
    if(!len||len==48)return false;
    int fd=open(path,O_WRONLY|O_CREAT|O_APPEND|O_NOFOLLOW,0600);
    if(fd<0)return false;
    struct stat st{};
    if(fstat(fd,&st)!=0||!S_ISREG(st.st_mode)||st.st_size<0){close(fd);return false;}
    char row[120];
    int count=std::snprintf(row,sizeof row,"R7 %s state=%u action=%u value=%u\n",event,state,action,value);
    if(count<=0||count>=static_cast<int>(sizeof row)){close(fd);return false;}
    // A complete recent trace is more useful than a file permanently full
    // of stale events. Clear only this dedicated diagnostic, never game data.
    constexpr off_t kMaxTrace=32768;
    if(st.st_size+count>kMaxTrace&&ftruncate(fd,0)!=0){close(fd);return false;}
    size_t done=0;
    while(done<static_cast<size_t>(count)){
        ssize_t n=write(fd,row+done,static_cast<size_t>(count)-done);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){close(fd);return false;}
        done+=static_cast<size_t>(n);
    }
    return close(fd)==0;
}
}
