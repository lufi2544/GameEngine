// Billboard sprite: a quad with no vertex buffer. The CPU computes the 4 world corners (CameraComputeBillboard)
// and the 4 vertices of a triangle strip pick theirs with the vertex id. The twin of sprite_vs.hlsl.

#include "common.metali"
#include "shadows.metali"

#define MAX_SHADOW_LIGHTS 8 // light.h

struct sprite_buffer_t // constant_buffer_sprite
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
    float    clip_under_ground; // as in triangle_vs
};

vertex sprite_vertex_out_t sprite_vs(uint id [[vertex_id]], constant sprite_buffer_t &b [[buffer(1)]],
                                     depthcube_array<float> shadow_maps [[texture(3)]])
{
    sprite_vertex_out_t o;
    o.pos = b.view_projection * float4(b.corners[id].xyz, 1.0f);
    o.clip[0] = (b.clip_under_ground > 0.0f) ? (b.corners[id].y - 0.001f) : 1.0f;
    // id 0 -> (0,0) top left, 1 -> (1,0), 2 -> (0,1), 3 -> (1,1) bottom right. Texture v grows downwards.
    o.uv  = mix(b.uv_piece.xy, b.uv_piece.zw, float2(id & 1, (id >> 1) & 1));
    o.uv_limits = b.uv_limits;

    // How much of the character each light sees, from the feet to the head: it goes into a shadow little by little.
    o.light = b.light.rgb;
    for(uint shadow = 0; shadow < b.shadow_count; ++shadow)
    {
        float visible = 0.0f;
        for(int step = 0; step < 4; ++step)
        {
            float3 where = b.shadow_points.xyz + float3(0.0f, b.shadow_points.w * (0.2f + 0.2f * (float)step), 0.0f);
            visible += ShadowVisibility(shadow_maps, shadow, b.shadow_position[shadow].xyz, b.shadow_position[shadow].w,
                                        where, 0.03f) * 0.25f;
        }
        o.light += b.shadow_light[shadow].rgb * visible;
    }
    return o;
}
