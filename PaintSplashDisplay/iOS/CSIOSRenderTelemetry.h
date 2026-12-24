#ifndef CS_IOS_RENDER_TELEMETRY_H
#define CS_IOS_RENDER_TELEMETRY_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct CSIOSRenderBudget {
    uint64_t conservativeOneXBytes;
    uint64_t extraGPUBytesBudget;
    uint32_t maxTextureDimension;
    bool fresh;
} CSIOSRenderBudget;
// Producer: actual renderer allocation metadata from a serialized frame boundary.
// No game data, no assumed FPS, no Vulkan writes by this observation.
void cs_ios_render_budget_publish(uint64_t observedOneXBytes,uint32_t maxTextureDimension);
// Renderer allocation failure reports actual fallback, not measured FPS.
void cs_ios_framegen_set_allocation_failed(bool failed);
bool cs_ios_framegen_allocation_failed(void);
// Latest policy-selected scale (not confirmed drawable/GPU allocation).
void cs_ios_render_budget_set_policy_scale(unsigned percent);
unsigned cs_ios_render_budget_policy_scale_percent(void);
// UI consumer (iOS device): conservative reserve from actual process headroom.
bool cs_ios_render_budget_read(CSIOSRenderBudget *out);
uint64_t cs_ios_render_budget_conservative(uint64_t observedOneXBytes);
uint64_t cs_ios_render_budget_safe_extra(uint64_t availableProcessBytes);
#ifdef __cplusplus
}
#endif
#endif
