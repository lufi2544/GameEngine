// Copies the finished image to the window, pixel by pixel (point sampling: no blending with its neighbours).
// The twin of blit_ps.hlsl.

#include "common.metali"

fragment float4 blit_ps(fullscreen_out_t input [[stage_in]], texture2d<float> scene_texture [[texture(0)]])
{
    return scene_texture.sample(k_sampler_point, input.uv);
}
