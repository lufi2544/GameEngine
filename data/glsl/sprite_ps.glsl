// The twin of ../sprite_ps.hlsl.
//
// Pixel art sprite. Alpha is cut, not blended: a pixel is either fully drawn or not drawn at all, so the sprite
// writes depth like any solid object and needs no sorting against the rest of the scene.
// The light is one value for the whole sprite (LightOnSprite in light.cpp): the drawing already has its own shading.

layout(binding = 0) uniform sampler2D SpriteTexture; // point: one texel per screen pixel area, crisp pixel art

layout(location = 0) in vec2 in_uv;
layout(location = 1) flat in vec4 in_uv_limits;
layout(location = 2) flat in vec3 in_light;
layout(location = 0) out vec4 out_color;

void main()
{
    // On the edge of the quad the GPU can ask for a point a little out of it (MSAA: the middle of the pixel may be outside):
    // in a sheet that is the drawing next to it.
    vec4 color = texture(SpriteTexture, clamp(in_uv, in_uv_limits.xy, in_uv_limits.zw));
    if(color.a - 0.5 < 0.0)
    {
        discard; // transparent texel: no color and no depth written
    }
    out_color = vec4(color.rgb * in_light, 1.0);
}
