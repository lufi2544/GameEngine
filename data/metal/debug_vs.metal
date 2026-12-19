// Debug shapes (debug_draw.h): world space triangles with a colour each, drawn on top of the scene. The twin of debug_vs.hlsl.

#include "common.metali"

struct debug_draw_buffer_t // constant_buffer_debug_draw
{
    float4x4 view_projection;
};

vertex debug_vertex_out_t debug_vs(debug_vertex_in_t input [[stage_in]], constant debug_draw_buffer_t &b [[buffer(1)]])
{
    debug_vertex_out_t o;
    o.pos = b.view_projection * float4(input.pos, 1.0f);
    o.color = float4(SRGBToLinear(input.color.rgb), input.color.a);
    o.pick_id = input.pick_id;
    return o;
}
