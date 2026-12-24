#include "CSIOSRenderTelemetry.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>
#include <mutex>
#if defined(__APPLE__) && defined(PAINTSPLASH_TARGET_IOS)
#include <TargetConditionals.h>
#include <os/proc.h>
#endif
namespace {
using Clock=std::chrono::steady_clock;
constexpr uint64_t MiB=1024ull*1024ull;
std::mutex mutex;
Clock::time_point sampledAt{};
uint64_t observed=0;
uint32_t dimension=0;
std::atomic<unsigned> policyScale{100};
std::atomic<bool> framegenAllocationFailed{false};
}
extern "C" uint64_t cs_ios_render_budget_conservative(uint64_t n) {
    // Include transient replacement, hidden TV-shaped effects and future
    // screen-shaped resources by conservatively tripling the known chain.
    // Unknown chain remains unavailable rather than an optimistic guess.
    if(!n||n>std::numeric_limits<uint64_t>::max()/3)return 0;
    return std::max<uint64_t>(128*MiB,n*3);
}
extern "C" uint64_t cs_ios_render_budget_safe_extra(uint64_t available) {
    // iOS process allowance is a changing headroom observation, not a GPU
    // heap guarantee. Keep a large reserve for title content/shaders and take
    // only half of the remaining allowance, capped at a reasonable increment even on larger-memory devices.
    constexpr uint64_t reserve=512*MiB;
    return available>reserve?std::min<uint64_t>((available-reserve)/2,2048*MiB):0;
}
extern "C" void cs_ios_render_budget_publish(uint64_t n,uint32_t maxTextureDimension) {
    std::lock_guard<std::mutex> lock(mutex);
    observed=n;dimension=maxTextureDimension;sampledAt=Clock::now();
}
extern "C" bool cs_ios_render_budget_read(CSIOSRenderBudget* out) {
    if(!out)return false;
    *out={};
    uint64_t estimate=0;uint32_t maxDimension=0;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if(sampledAt==Clock::time_point{}||Clock::now()-sampledAt>std::chrono::seconds(3))return false;
        estimate=cs_ios_render_budget_conservative(observed);
        maxDimension=dimension;
    }
    if(!estimate||!maxDimension)return false;
    uint64_t available=0;
#if defined(__APPLE__) && defined(PAINTSPLASH_TARGET_IOS) && TARGET_OS_IOS
    available=os_proc_available_memory();
#else
    // Never fabricate process headroom in a host test.
    return false;
#endif
    out->conservativeOneXBytes=estimate;
    out->maxTextureDimension=maxDimension;
    out->extraGPUBytesBudget=cs_ios_render_budget_safe_extra(available);
    out->fresh=available>0;
    return out->fresh;
}

extern "C" void cs_ios_render_budget_set_policy_scale(unsigned percent){
    if(percent==100||percent==125||percent==150||percent==200||percent==250||percent==300)
        policyScale.store(percent,std::memory_order_release);
}
extern "C" unsigned cs_ios_render_budget_policy_scale_percent(void){
    return policyScale.load(std::memory_order_acquire);
}

extern "C" void cs_ios_framegen_set_allocation_failed(bool failed){framegenAllocationFailed.store(failed,std::memory_order_release);}
extern "C" bool cs_ios_framegen_allocation_failed(void){return framegenAllocationFailed.load(std::memory_order_acquire);}
