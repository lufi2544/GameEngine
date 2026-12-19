// ID buffer pass for meshes: same vertices and same mvp as triangle_vs, so the ID image matches the screen.
// Only the position is needed. Also the shadow maps' (only their depth). The twin of id_vs.hlsl.

#include "common.metali"

struct id_vertex_out_t
{
    float4 pos [[position]];
};

vertex id_vertex_out_t id_vs(mesh_vertex_in_t input [[stage_in]], constant mvp_buffer_t &b [[buffer(1)]])
{
    id_vertex_out_t o;
    o.pos = b.mvp * float4(input.pos, 1.0f);
    return o;
}
