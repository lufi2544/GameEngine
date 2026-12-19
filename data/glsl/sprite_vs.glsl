// The twin of ../sprite_vs.hlsl. Needs shadows.glsli.
//
// Billboard sprite: a quad with no vertex buffer. The CPU computes the 4 world corners (CameraComputeBillboard)
// and the 4 vertices of a triangle strip pick theirs with gl_VertexID.

#define MAX_SHADOW_LIGHTS 8 // light.h

layout(std140, binding = 5) uniform SpriteBuffer
{
    mat4  view_projection;
    vec4  corners[4]; // xyz: top left, top right, bottom left, bottom right
    vec4  light;      // rgb linear: one light for the whole sprite, it stays flat
    vec4  shadow_light[MAX_SHADOW_LIGHTS];    // rgb: more light, from each light with shadows, if it gets to it
    vec4  shadow_position[MAX_SHADOW_LIGHTS]; // xyz + radius of that light
    vec4  shadow_points;                      // feet xyz + height
    vec4  uv_piece;  // of the texture: left, top, right, bottom (a drawing of a sheet, or all of it)
    vec4  uv_limits; // the same, half a texel inside
    uint  shadow_count;
    float clip_under_ground; // as in triangle_vs.glsl
};

layout(location = 0) out vec2 out_uv;
layout(location = 1) flat out vec4 out_uv_limits;
layout(location = 2) flat out vec3 out_light; // sprite_id_ps.glsl does not read it
out float gl_ClipDistance[1];

void main()
{
    int id = gl_VertexID;
    gl_Position = view_projection * vec4(corners[id].xyz, 1.0);
    gl_ClipDistance[0] = (clip_under_ground > 0.0) ? (corners[id].y - 0.001) : 1.0;
    // id 0 -> (0,0) top left, 1 -> (1,0), 2 -> (0,1), 3 -> (1,1) bottom right. Texture v grows downwards.
    out_uv = mix(uv_piece.xy, uv_piece.zw, vec2(id & 1, (id >> 1) & 1));
    out_uv_limits = uv_limits;

    // How much of the character each light sees, from the feet to the head: it goes into a shadow little by little.
    out_light = light.rgb;
    for(uint shadow = 0u; shadow < shadow_count; ++shadow)
    {
        float visible = 0.0;
        for(int at = 0; at < 4; ++at)
        {
            vec3 where = shadow_points.xyz + vec3(0.0, shadow_points.w * (0.2 + 0.2 * float(at)), 0.0);
            visible += ShadowVisibility(shadow, shadow_position[shadow].xyz, shadow_position[shadow].w, where, 0.03) * 0.25;
        }
        out_light += shadow_light[shadow].rgb * visible;
    }
}
