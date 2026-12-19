// The twin of ../id_vs.hlsl.
//
// ID buffer pass for meshes (and the shadow maps): same vertices and same mvp as triangle_vs.glsl, so the ID image matches
// the screen. Only the position is needed.

layout(std140, binding = 0) uniform MVPBuffer
{
    mat4 mvp;
};

layout(location = 0) in vec3 in_pos;

// The depth has to be, to the last bit, the one of triangle_vs.glsl.
invariant gl_Position;

void main()
{
    gl_Position = mvp * vec4(in_pos, 1.0);
}
