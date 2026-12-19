// Pixel art sprite. Alpha is cut, not blended: a pixel is either fully drawn or not drawn at all, so the sprite
// writes depth like any solid object and needs no sorting against the rest of the scene.
// The light is one value for the whole sprite (LightOnSprite in light.cpp): the drawing already has its own shading.
// The twin of sprite_ps.hlsl.

#include "common.metali"

fragment float4 sprite_ps(sprite_pixel_in_t input [[stage_in]], texture2d<float> sprite_texture [[texture(0)]])
{
    // On the edge of the quad the GPU can ask for a point a little out of it (MSAA: the middle of the pixel may be outside):
    // in a sheet that is the drawing next to it.
    float4 color = sprite_texture.sample(k_sampler_point, clamp(input.uv, input.uv_limits.xy, input.uv_limits.zw));
    if(color.a - 0.5f < 0.0f)
    {
        discard_fragment(); // transparent texel: discard the pixel, no color and no depth written
    }
    return float4(color.rgb * input.light, 1.0f);
}
