// Pixel art sprite. Alpha is cut, not blended: a pixel is either fully drawn or not drawn at all, so the sprite
// writes depth like any solid object and needs no sorting against the rest of the scene.
// The light is one value for the whole sprite (LightOnSprite in light.cpp): the drawing already has its own shading.

Texture2D    SpriteTexture : register(t0);
SamplerState SpriteSampler : register(s0); // point: one texel per screen pixel area, crisp pixel art

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
    nointerpolation float4 uv_limits : TEXCOORD1;
    nointerpolation float3 light : TEXCOORD2;
};

float4 main(PS_IN input) : SV_TARGET
{
    // On the edge of the quad the GPU can ask for a point a little out of it (MSAA: the middle of the pixel may be outside):
    // in a sheet that is the drawing next to it.
    float4 color = SpriteTexture.Sample(SpriteSampler, clamp(input.uv, input.uv_limits.xy, input.uv_limits.zw));
    clip(color.a - 0.5f); // transparent texel: discard the pixel, no color and no depth written
    return float4(color.rgb * input.light, 1.0f);
}
