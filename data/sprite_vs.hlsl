// Billboard sprite: a quad with no vertex buffer. The CPU computes the 4 world corners (CameraComputeBillboard)
// and the 4 vertices of a triangle strip pick theirs with SV_VertexID.

#include "shadows.hlsli"

#define MAX_SHADOW_LIGHTS 8 // light.h

cbuffer SpriteBuffer : register(b0)
{
    float4x4 view_projection;
    float4   corners[4]; // xyz: top left, top right, bottom left, bottom right
    float4   light;      // rgb linear: one light for the whole sprite, it stays flat
    float4   shadow_light[MAX_SHADOW_LIGHTS];    // rgb: more light, from each light with shadows, if it gets to it
    float4   shadow_position[MAX_SHADOW_LIGHTS]; // xyz + radius of that light
    float4   shadow_points;                      // feet xyz + height
    float4   uv_piece;  // of the texture: left, top, right, bottom (a drawing of a sheet, or all of it)
    float4   uv_limits; // the same, half a texel inside
    uint     shadow_count;
    float    clip_under_ground; // as in triangle_vs.hlsl
};

struct VS_OUT
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
    nointerpolation float4 uv_limits : TEXCOORD1;
    nointerpolation float3 light : TEXCOORD2; // sprite_id_ps.hlsl does not read it, nor the last one
    float clip : SV_ClipDistance0;
};

VS_OUT main(uint id : SV_VertexID)
{
    VS_OUT o;
    o.pos = mul(view_projection, float4(corners[id].xyz, 1.0f));
    o.clip = (clip_under_ground > 0.0f) ? (corners[id].y - 0.001f) : 1.0f;
    // id 0 -> (0,0) top left, 1 -> (1,0), 2 -> (0,1), 3 -> (1,1) bottom right. Texture v grows downwards.
    o.uv  = lerp(uv_piece.xy, uv_piece.zw, float2(id & 1, (id >> 1) & 1));
    o.uv_limits = uv_limits;

    // How much of the character each light sees, from the feet to the head: it goes into a shadow little by little.
    o.light = light.rgb;
    for(uint shadow = 0; shadow < shadow_count; ++shadow)
    {
        float visible = 0.0f;
        for(int step = 0; step < 4; ++step)
        {
            float3 where = shadow_points.xyz + float3(0.0f, shadow_points.w * (0.2f + 0.2f * step), 0.0f);
            visible += ShadowVisibility(shadow, shadow_position[shadow].xyz, shadow_position[shadow].w, where, 0.03f) * 0.25f;
        }
        o.light += shadow_light[shadow].rgb * visible;
    }
    return o;
}
