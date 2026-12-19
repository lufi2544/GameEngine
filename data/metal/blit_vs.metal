// Fullscreen triangle without vertex buffer: the 3 vertices are made from the vertex id.
// One big triangle that covers the viewport (and gets clipped) is cheaper than a quad of 2 triangles
// and has no diagonal seam. The twin of blit_vs.hlsl.

#include "common.metali"

vertex fullscreen_out_t blit_vs(uint id [[vertex_id]])
{
    // id 0 -> (0,0), 1 -> (2,0), 2 -> (0,2) in uv space.
    float2 uv = float2((id << 1) & 2, id & 2);

    fullscreen_out_t o;
    o.uv  = uv;
    o.pos = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    return o;
}
