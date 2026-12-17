// Debug shapes (debug_draw.h): world space triangles with a colour each, drawn on top of the scene.

cbuffer DebugDrawBuffer : register(b0)
{
    float4x4 view_projection;
};

struct VS_IN
{
    float3 pos     : POSITION;
    float4 color   : COLOR;   // R8G8B8A8_UNORM: the sRGB bytes written by the engine, as 0..1
    uint   pick_id : PICK_ID; // for the ID buffer pass (debug_id_ps.hlsl)
};

struct VS_OUT
{
    float4 pos   : SV_POSITION;
    float4 color : COLOR;
    nointerpolation uint pick_id : PICK_ID; // an id is not blended between vertices: every pixel gets it as is
};

// sRGB value -> linear light. The scene image is an sRGB texture: it expects linear values and encodes them back
// when it stores them, so the colour written in code is the colour that ends up in the image.
float3 SRGBToLinear(float3 c)
{
    return (c <= 0.04045f) ? (c / 12.92f) : pow((c + 0.055f) / 1.055f, 2.4f);
}

VS_OUT main(VS_IN input)
{
    VS_OUT o;
    o.pos = mul(view_projection, float4(input.pos, 1.0f));
    o.color = float4(SRGBToLinear(input.color.rgb), input.color.a);
    o.pick_id = input.pick_id;
    return o;
}
