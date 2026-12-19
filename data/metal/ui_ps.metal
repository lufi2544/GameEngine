// UI (ui_draw.h): the atlas texel (a glyph pixel, or the white block for plain rectangles) times the vertex colour.
// Point sampling: the font is pixel art, it must not be smoothed. The twin of ui_ps.hlsl.

#include "common.metali"

struct ui_pixel_in_t
{
    float4 pos   [[position]];
    float2 uv    [[user(uv)]];
    float4 color [[user(color)]];
};

fragment float4 ui_ps(ui_pixel_in_t input [[stage_in]], texture2d<float> ui_atlas [[texture(0)]])
{
    return ui_atlas.sample(k_sampler_point, input.uv) * input.color;
}
