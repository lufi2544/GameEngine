// Copies the internal low resolution image to the window.
// The sampler is POINT: every window pixel takes the colour of exactly one internal pixel, no blending
// with its neighbours, so the pixel art stays sharp. The scale is a whole number, so every internal
// pixel becomes the same NxN block.

Texture2D    SceneTexture : register(t0);
SamplerState PointClamp   : register(s0);

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float4 main(PS_IN input) : SV_TARGET
{
    return SceneTexture.Sample(PointClamp, input.uv);
}
