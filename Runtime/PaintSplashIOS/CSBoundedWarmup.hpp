#pragma once
#include <cstdint>
namespace csios {
constexpr uint64_t kWarmupLimitMS=5000;
constexpr bool warmupContinue(bool active,bool cached,unsigned holdState,bool idle,uint64_t elapsedMS) noexcept {
    return active&&cached&&holdState!=0&&!(holdState==2&&idle)&&elapsedMS<kWarmupLimitMS;
}
}
