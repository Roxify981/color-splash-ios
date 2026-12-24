#include "CSIOSRenderTelemetry.h"
#include <cassert>
#include <cstdio>
int main(){
 constexpr uint64_t MiB=1024ull*1024;
 assert(cs_ios_render_budget_conservative(0)==0);
 assert(cs_ios_render_budget_conservative(10*MiB)==128*MiB);
 assert(cs_ios_render_budget_conservative(100*MiB)==300*MiB);
 assert(cs_ios_render_budget_conservative(UINT64_MAX)==0);
 assert(cs_ios_render_budget_safe_extra(512*MiB)==0);
 assert(cs_ios_render_budget_safe_extra(1024*MiB)==256*MiB);
 assert(cs_ios_render_budget_safe_extra(4096*MiB)==1792*MiB);
 assert(cs_ios_render_budget_safe_extra(8192*MiB)==2048*MiB);
 // A 3x request needs 8 × base chain extra bytes. On a high-memory
 // device, the conservative minimum base chain can now actually fit.
 assert(cs_ios_render_budget_safe_extra(4096*MiB)>=8*cs_ios_render_budget_conservative(10*MiB));
 assert(!cs_ios_framegen_allocation_failed());
 cs_ios_framegen_set_allocation_failed(true);assert(cs_ios_framegen_allocation_failed());
 cs_ios_framegen_set_allocation_failed(false);assert(!cs_ios_framegen_allocation_failed());
 assert(cs_ios_render_budget_policy_scale_percent()==100);
 cs_ios_render_budget_set_policy_scale(150);
 assert(cs_ios_render_budget_policy_scale_percent()==150);
 cs_ios_render_budget_set_policy_scale(777);
 assert(cs_ios_render_budget_policy_scale_percent()==150);
 CSIOSRenderBudget s{};assert(!cs_ios_render_budget_read(&s));
 cs_ios_render_budget_publish(100*MiB,8192);
 // No Apple OS memory query; must stay invalid on this host.
#if !defined(__APPLE__)
 assert(!cs_ios_render_budget_read(&s)&&!s.fresh);
#endif
 std::puts("PASS conservative real-allocation budget arithmetic; no fabricated host GPU headroom");
}
