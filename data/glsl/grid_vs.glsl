// The twin of ../grid_vs.hlsl.

layout(location = 0) out vec2 out_ndc;

void main()
{
    // Full-screen quad: 4 vertices, a triangle strip
    // 0:(-1,+1)  1:(+1,+1)
    // 2:(-1,-1)  3:(+1,-1)
    vec2 pos = vec2(((gl_VertexID & 1) != 0) ? 1.0 : -1.0, ((gl_VertexID & 2) != 0) ? -1.0 : 1.0);
    gl_Position = vec4(pos, 0.0, 1.0);
    out_ndc = pos;
}
