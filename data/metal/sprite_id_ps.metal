// ID buffer for sprites: the same alpha cut as sprite_ps, so a click on the transparent part of a sprite picks
// whatever is behind it, not the sprite. The twin of sprite_id_ps.hlsl.

#include "common.metali"

fragment uint sprite_id_ps(sprite_pixel_in_t input [[stage_in]], texture2d<float> sprite_texture [[texture(0)]],
                           constant id_buffer_t &b [[buffer(2)]])
{
    float4 color = sprite_texture.sample(k_sampler_point, clamp(input.uv, input.uv_limits.xy, input.uv_limits.zw)); // as in sprite_ps
    if(color.a - 0.5f < 0.0f)
    {
        discard_fragment();
    }
    return b.entity_id;
}
