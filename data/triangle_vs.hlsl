
cbuffer MVPBuffer : register(b0)
{
    float4x4 mvp;
    float4x4 world; // the lights are in world space: where each vertex is there
    float    clip_under_ground; // 1 in the reflection: only what is over the ground is in it, and not the ground itself
};

struct VS_IN
{
    float3 pos   : POSITION;
    float4 color : COLOR;
    float2 uv    : TEXCOORD0;
};

struct VS_OUT
{
    float4 pos       : SV_POSITION;
    float4 color     : COLOR;
    float2 uv        : TEXCOORD0;
    float3 world_pos : TEXCOORD1;
    float  clip      : SV_ClipDistance0; // < 0: cut. Last: the pixel shaders do not read it
};

VS_OUT main(VS_IN input)
{
    VS_OUT o;
    o.pos       = mul(mvp, float4(input.pos, 1.0f));
    o.color     = input.color;
    o.uv        = input.uv;
    o.world_pos = mul(world, float4(input.pos, 1.0f)).xyz;
    o.clip      = (clip_under_ground > 0.0f) ? (o.world_pos.y - 0.001f) : 1.0f;
    return o;
}
