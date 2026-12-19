// The HDR scene + its glow (bloom_ps) -> the normal image (0..1), the one the UI, the screenshots and the window use.
// No tonemapping: where nothing is over white, nothing changes by a single value. What is over white is cut at white,
// channel by channel, so a very bright pink goes towards white in its middle, like a real neon. The twin of compose_ps.hlsl.

#include "common.metali"

struct bloom_buffer_t // constant_buffer_bloom
{
    float2 texel;
    int    mode;
    float  strength;
};

fragment float4 compose_ps(fullscreen_out_t input [[stage_in]], texture2d<float> scene [[texture(0)]],
                           texture2d<float> bloom [[texture(1)]], constant bloom_buffer_t &b [[buffer(0)]])
{
    float3 scene_color = scene.read(uint2(input.pos.xy)).rgb;
    float3 bloom_color = bloom.sample(k_sampler_linear_clamp, input.uv, level(0)).rgb;
    return float4(saturate(scene_color + bloom_color * b.strength), 1.0f);
}
