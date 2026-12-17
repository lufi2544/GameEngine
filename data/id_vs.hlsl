// ID buffer pass for meshes: same vertices and same mvp as triangle_vs.hlsl, so the ID image matches the screen.
// Only the position is needed.

cbuffer MVPBuffer : register(b0)
{
    float4x4 mvp;
};

struct VS_IN
{
    float3 pos   : POSITION;
    float4 color : COLOR;     // in the input layout, unused here
    float2 uv    : TEXCOORD0; // in the input layout, unused here
};

float4 main(VS_IN input) : SV_POSITION
{
    return mul(mvp, float4(input.pos, 1.0f));
}
