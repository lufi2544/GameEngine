// Bloom: the glow around what is brighter than white, as in a camera or in the eye. What is over white is copied to an
// image of half the size, that one to another of half of it, and so on: in the small ones one pixel is a big piece of the
// screen, so blurring it costs almost nothing. On the way back each one is added to the next bigger: a strong glow near
// the light and a faint wide one. compose_ps puts the result over the scene. The twin of bloom_ps.hlsl.

#include "common.metali"

#define BLOOM_BRIGHT 0 // the scene -> half size, only what is over white
#define BLOOM_DOWN   1 // -> half the size
#define BLOOM_UP     2 // -> twice the size, added to what is there (blend state)

struct bloom_buffer_t // constant_buffer_bloom
{
    float2 texel; // size of a pixel of Source, in uv
    int    mode;
    float  strength; // compose_ps
};

inline float3 OverWhite(float3 color)
{
    // How much its brightest channel is over white, with the colour of the whole: cutting each channel on its own, the
    // glow of a pink neon would be red.
    float brightest = max(color.r, max(color.g, color.b));
    color *= max(brightest - 1.0f, 0.0f) / max(brightest, 1.0f);
    return min(color, 64.0f); // a top: one absurdly bright pixel must not cover the screen
}

fragment float4 bloom_ps(fullscreen_out_t input [[stage_in]], texture2d<float> source [[texture(0)]],
                         constant bloom_buffer_t &b [[buffer(0)]])
{
    float3 sum = 0.0f;
    if(b.mode == BLOOM_UP)
    {
        // 3x3 with the middle weighing more: smooth, without squares.
        for(int y = -1; y <= 1; ++y)
        {
            for(int x = -1; x <= 1; ++x)
            {
                float weight = (float)((2 - abs(x)) * (2 - abs(y))) / 16.0f;
                sum += source.sample(k_sampler_linear_clamp, input.uv + float2(x, y) * b.texel, level(0)).rgb * weight;
            }
        }
        return float4(sum, 1.0f);
    }

    // 4 samples, each the average of 4 pixels.
    for(int corner = 0; corner < 4; ++corner)
    {
        float2 offset = float2((corner & 1) ? 1.0f : -1.0f, (corner & 2) ? 1.0f : -1.0f) * b.texel;
        float3 color = source.sample(k_sampler_linear_clamp, input.uv + offset, level(0)).rgb;
        sum += (b.mode == BLOOM_BRIGHT) ? OverWhite(color) : color;
    }
    return float4(sum * 0.25f, 1.0f);
}
