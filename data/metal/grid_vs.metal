// The grid of the floor: a quad over the whole screen, the pixel shader finds the ground under each pixel.
// The twin of grid_vs.hlsl.

#include "common.metali"

struct grid_vertex_out_t
{
    float4 pos [[position]];
    float2 ndc [[user(ndc)]];
};

vertex grid_vertex_out_t grid_vs(uint id [[vertex_id]])
{
    // Full-screen quad: 4 vertices, triangle strip
    // 0:(-1,+1)  1:(+1,+1)
    // 2:(-1,-1)  3:(+1,-1)
    float2 pos;
    pos.x = (id & 1) ? 1.0f : -1.0f;
    pos.y = (id & 2) ? -1.0f : 1.0f;

    grid_vertex_out_t o;
    o.pos = float4(pos, 0.0f, 1.0f);
    o.ndc = pos;
    return o;
}
