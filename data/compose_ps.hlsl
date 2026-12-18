// The HDR scene + its glow (bloom_ps.hlsl) -> the normal image (0..1), the one the UI, the screenshots and the window use.
// No tonemapping: where nothing is over white, nothing changes by a single value. What is over white is cut at white,
// channel by channel, so a very bright pink goes towards white in its middle, like a real neon.

Texture2D    Scene       : register(t0);
Texture2D    Bloom       : register(t1);
SamplerState LinearClamp : register(s0);

cbuffer BloomBuffer : register(b0)
{
    float2 texel;
    int    mode;
    float  strength;
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float4 main(PS_IN input) : SV_TARGET
{
    float3 scene = Scene.Load(int3(int2(input.pos.xy), 0)).rgb;
    float3 bloom = Bloom.SampleLevel(LinearClamp, input.uv, 0).rgb;
    return float4(saturate(scene + bloom * strength), 1.0f);
}
