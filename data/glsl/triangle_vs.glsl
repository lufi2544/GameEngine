// The twin of ../triangle_vs.hlsl.

layout(std140, binding = 0) uniform MVPBuffer
{
    mat4  mvp;
    mat4  world; // the lights are in world space: where each vertex is there
    float clip_under_ground; // 1 in the reflection: only what is over the ground is in it, and not the ground itself
};

layout(location = 0) in vec3 in_pos;
layout(location = 2) in vec2 in_uv; // 1 is the colour: nothing reads it

layout(location = 0) out vec2 out_uv;
layout(location = 1) out vec3 out_world_pos;

invariant gl_Position; // id_vs.glsl
out float gl_ClipDistance[1]; // < 0: cut

void main()
{
    gl_Position = mvp * vec4(in_pos, 1.0);
    out_uv = in_uv;
    out_world_pos = (world * vec4(in_pos, 1.0)).xyz;
    gl_ClipDistance[0] = (clip_under_ground > 0.0) ? (out_world_pos.y - 0.001) : 1.0;
}
