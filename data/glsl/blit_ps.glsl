// The twin of ../blit_ps.hlsl: copies the finished image to the window, pixel by pixel. SceneTexture is that image seen as
// plain bytes (renderer_t::scene_resolved_bytes): they are already what the monitor wants.

layout(binding = 0) uniform sampler2D SceneTexture;

layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 out_color;

void main()
{
    out_color = texture(SceneTexture, in_uv);
}
