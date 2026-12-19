// The twin of ../blit_vs.hlsl.
//
// Fullscreen triangle without vertex buffer: the 3 vertices are made from gl_VertexID. One big triangle that covers the
// viewport (and gets clipped) is cheaper than a quad of 2 triangles and has no diagonal seam.

layout(location = 0) out vec2 out_uv;

void main()
{
    // id 0 -> (0,0), 1 -> (2,0), 2 -> (0,2) in uv space.
    vec2 uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    out_uv = uv;
    gl_Position = vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
}
