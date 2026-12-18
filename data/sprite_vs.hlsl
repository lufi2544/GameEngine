// Billboard sprite: a quad with no vertex buffer. The CPU computes the 4 world corners (CameraComputeBillboard)
// and the 4 vertices of a triangle strip pick theirs with SV_VertexID.

cbuffer SpriteBuffer : register(b0)
{
    float4x4 view_projection;
    float4   corners[4]; // xyz: top left, top right, bottom left, bottom right
    float4   light;      // rgb linear: one light for the whole sprite, it stays flat
};

struct VS_OUT
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
    nointerpolation float3 light : TEXCOORD1; // last: sprite_id_ps.hlsl does not read it
};

VS_OUT main(uint id : SV_VertexID)
{
    VS_OUT o;
    o.pos = mul(view_projection, float4(corners[id].xyz, 1.0f));
    // id 0 -> (0,0) top left, 1 -> (1,0), 2 -> (0,1), 3 -> (1,1) bottom right. Texture v grows downwards.
    o.uv  = float2(id & 1, (id >> 1) & 1);
    o.light = light.rgb;
    return o;
}
