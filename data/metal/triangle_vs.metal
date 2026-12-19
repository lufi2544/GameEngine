// A mesh: position, colour and uv to the pixel shader, and where it is in the world (the lights are there).
// The twin of triangle_vs.hlsl.

#include "common.metali"

vertex mesh_vertex_out_t triangle_vs(mesh_vertex_in_t input [[stage_in]], constant mvp_buffer_t &b [[buffer(1)]])
{
    mesh_vertex_out_t o;
    o.pos       = b.mvp * float4(input.pos, 1.0f);
    o.color     = input.color;
    o.uv        = input.uv;
    o.world_pos = (b.world * float4(input.pos, 1.0f)).xyz;
    o.clip[0]   = (b.clip_under_ground > 0.0f) ? (o.world_pos.y - 0.001f) : 1.0f;
    return o;
}
