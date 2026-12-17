// UI (ui_draw.h): the atlas texel (a glyph pixel, or the white block for plain rectangles) times the vertex colour.
// Point sampling: the font is pixel art, it must not be smoothed.

Texture2D    UIAtlas   : register(t0);
SamplerState UISampler : register(s0);

struct PS_IN
{
    float4 pos   : SV_POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR;
};

float4 main(PS_IN input) : SV_TARGET
{
    return UIAtlas.Sample(UISampler, input.uv) * input.color;
}
