// The twin of ../compose_ps.hlsl.
//
// The HDR scene + its glow (bloom_ps.glsl) -> the normal image (0..1), the one the UI, the screenshots and the window use.
// No tonemapping: where nothing is over white, nothing changes by a single value. What is over white is cut at white,
// channel by channel, so a very bright pink goes towards white in its middle, like a real neon.

layout(binding = 0) uniform sampler2D Scene;
layout(binding = 1) uniform sampler2D Bloom;

layout(std140, binding = 6) uniform BloomBuffer
{
    vec2  texel;
    int   mode;
    float strength;
};

layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 out_color;

void main()
{
    vec3 scene = texelFetch(Scene, ivec2(gl_FragCoord.xy), 0).rgb;
    vec3 bloom = textureLod(Bloom, in_uv, 0.0).rgb;
    out_color = vec4(clamp(scene + bloom * strength, 0.0, 1.0), 1.0);
}
