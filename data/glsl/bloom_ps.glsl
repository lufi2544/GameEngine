// The twin of ../bloom_ps.hlsl.
//
// Bloom: the glow around what is brighter than white, as in a camera or in the eye. What is over white is copied to an
// image of half the size, that one to another of half of it, and so on: in the small ones one pixel is a big piece of the
// screen, so blurring it costs almost nothing. On the way back each one is added to the next bigger: a strong glow near
// the light and a faint wide one. compose_ps.glsl puts the result over the scene.

#define BLOOM_BRIGHT 0 // the scene -> half size, only what is over white
#define BLOOM_DOWN   1 // -> half the size
#define BLOOM_UP     2 // -> twice the size, added to what is there (blend state)

layout(binding = 0) uniform sampler2D Source; // linear: between 4 pixels it gives their average

layout(std140, binding = 6) uniform BloomBuffer
{
    vec2  texel; // size of a pixel of Source, in uv
    int   mode;
    float strength; // compose_ps.glsl
};

layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 out_color;

vec3 OverWhite(vec3 color)
{
    // How much its brightest channel is over white, with the colour of the whole: cutting each channel on its own, the
    // glow of a pink neon would be red.
    float brightest = max(color.r, max(color.g, color.b));
    color *= max(brightest - 1.0, 0.0) / max(brightest, 1.0);
    return min(color, vec3(64.0)); // a top: one absurdly bright pixel must not cover the screen
}

void main()
{
    vec3 sum = vec3(0.0);
    if(mode == BLOOM_UP)
    {
        // 3x3 with the middle weighing more: smooth, without squares.
        for(int y = -1; y <= 1; ++y)
        {
            for(int x = -1; x <= 1; ++x)
            {
                float weight = float((2 - abs(x)) * (2 - abs(y))) / 16.0;
                sum += textureLod(Source, in_uv + vec2(x, y) * texel, 0.0).rgb * weight;
            }
        }
        out_color = vec4(sum, 1.0);
        return;
    }

    // 4 samples, each the average of 4 pixels.
    for(int corner = 0; corner < 4; ++corner)
    {
        vec2 offset = vec2(((corner & 1) != 0) ? 1.0 : -1.0, ((corner & 2) != 0) ? 1.0 : -1.0) * texel;
        vec3 color = textureLod(Source, in_uv + offset, 0.0).rgb;
        sum += (mode == BLOOM_BRIGHT) ? OverWhite(color) : color;
    }
    out_color = vec4(sum * 0.25, 1.0);
}
