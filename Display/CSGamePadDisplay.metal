#include <metal_stdlib>
using namespace metal;
struct CSVertex { float4 position [[position]]; float2 uv; };
vertex CSVertex cs_pad_vert(uint id [[vertex_id]]) {
    const float2 pts[3] = {float2(-1,1),float2(3,1),float2(-1,-3)};
    const float2 uv[3]  = {float2(0,0),float2(2,0),float2(0,2)};
    return {float4(pts[id],0,1), uv[id]};
}
fragment float4 cs_pad_frag(CSVertex in [[stage_in]], texture2d<float> image [[texture(0)]]) {
    constexpr sampler sampleState(coord::normalized, address::clamp_to_edge, filter::linear);
    return float4(image.sample(sampleState, in.uv).rgb,1);
}
