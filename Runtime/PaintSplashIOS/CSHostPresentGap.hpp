#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <climits>

namespace csios {
struct HostPresentSummary {
    unsigned samples=0,p99ms=0,maxms=0,over50=0,over100=0,over250=0,dropped=0;
};
class HostPresentGap {
    std::atomic<unsigned> mode{0}; // low bit active, other bits lifecycle epoch
    std::atomic_flag busy=ATOMIC_FLAG_INIT;
    std::atomic<unsigned> skipped{0};
    unsigned localMode=0;
    bool haveLast=false;
    uint64_t start=0,last=0;
    std::array<unsigned,1001> bins{};
    HostPresentSummary cur{};
    void reset(uint64_t now) noexcept {
        cur={};bins.fill(0);start=last=now;haveLast=true;
    }
public:
    void setActive(bool active) noexcept {
        unsigned prev=mode.load(std::memory_order_relaxed);
        for(;;){
            if(bool(prev&1u)==active)return;
            const unsigned next=((prev+2u)&~1u)|(active?1u:0u);
            if(mode.compare_exchange_weak(prev,next,std::memory_order_release,std::memory_order_relaxed))return;
        }
    }
    template<typename Clock>
    bool sample(Clock nowMS,HostPresentSummary& out) noexcept {
        if(!(mode.load(std::memory_order_acquire)&1u))return false;
        if(busy.test_and_set(std::memory_order_acquire)){
            skipped.fetch_add(1,std::memory_order_relaxed);return false;
        }
        const unsigned current=mode.load(std::memory_order_acquire);
        if(!(current&1u)){
            busy.clear(std::memory_order_release);return false;
        }
        const uint64_t now=nowMS(); // sampled under the try lock, no timestamp reordering
        if(!haveLast||current!=localMode||now<last){
            localMode=current;reset(now);skipped.exchange(0,std::memory_order_relaxed);
            busy.clear(std::memory_order_release);return false;
        }
        const unsigned d=static_cast<unsigned>(std::min<uint64_t>(now-last,UINT_MAX));last=now;
        ++cur.samples;++bins[std::min(d,1000u)];cur.maxms=std::max(cur.maxms,d);
        cur.over50+=(d>50);cur.over100+=(d>100);cur.over250+=(d>250);
        if(now-start<15000){busy.clear(std::memory_order_release);return false;}
        const uint64_t target=(uint64_t(cur.samples)*99u+99u)/100u;
        uint64_t total=0;unsigned bin=0;
        for(;bin<bins.size();++bin){total+=bins[bin];if(total>=target)break;}
        cur.p99ms=bin<1000?bin+1:cur.maxms; // conservative upper bound for saturated bin
        cur.dropped=skipped.exchange(0,std::memory_order_relaxed);out=cur;
        reset(now);busy.clear(std::memory_order_release);return true;
    }
};
}
