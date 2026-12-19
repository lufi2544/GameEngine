// The twin of ../ui_ps.hlsl.
//
// UI (ui_draw.h): the atlas texel (a glyph pixel, or the white block for plain rectangles) times the vertex colour.
// Point sampling: the font is pixel art, it must not be smoothed.

layout(binding = 0) uniform sampler2D UIAtlas;

layout(location = 0) in vec2 in_uv;
layout(location = 1) in vec4 in_color;
layout(location = 0) out vec4 out_color;

void main()
{
    out_color = texture(UIAtlas, in_uv) * in_color;
}
