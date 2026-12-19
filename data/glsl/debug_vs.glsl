// The twin of ../debug_vs.hlsl.
//
// Debug shapes (debug_draw.h): world space triangles with a colour each, drawn on top of the scene.

layout(std140, binding = 7) uniform DebugDrawBuffer
{
    mat4 view_projection;
};

layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec4 in_color;   // the sRGB bytes written by the engine, as 0..1
layout(location = 2) in uint in_pick_id; // for the ID buffer pass (debug_id_ps.glsl)

layout(location = 0) out vec4 out_color;
layout(location = 1) flat out uint out_pick_id; // an id is not blended between vertices: every pixel gets it as is

// sRGB value -> linear light. The finished image is an sRGB texture: it expects linear values and encodes them back
// when it stores them, so the colour written in code is the colour that ends up in the image.
vec3 SRGBToLinear(vec3 c)
{
    return mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, lessThanEqual(c, vec3(0.04045)));
}

void main()
{
    gl_Position = view_projection * vec4(in_pos, 1.0);
    out_color = vec4(SRGBToLinear(in_color.rgb), in_color.a);
    out_pick_id = in_pick_id;
}
