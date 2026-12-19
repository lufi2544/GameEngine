// The twin of ../sprite_id_ps.hlsl.
//
// ID buffer for sprites: the same alpha cut as sprite_ps.glsl, so a click on the transparent part of a sprite picks
// whatever is behind it, not the sprite.

layout(binding = 0) uniform sampler2D SpriteTexture;

layout(std140, binding = 2) uniform IdBuffer
{
    uint entity_id;
};

layout(location = 0) in vec2 in_uv;
layout(location = 1) flat in vec4 in_uv_limits;
layout(location = 0) out uint out_id;

void main()
{
    vec4 color = texture(SpriteTexture, clamp(in_uv, in_uv_limits.xy, in_uv_limits.zw)); // as in sprite_ps.glsl
    if(color.a - 0.5 < 0.0)
    {
        discard;
    }
    out_id = entity_id;
}
