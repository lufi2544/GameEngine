// Bloom: the glow around what is brighter than white, as in a camera or in the eye. What is over white is copied to an
// image of half the size, that one to another of half of it, and so on: in the small ones one pixel is a big piece of the
// screen, so blurring it costs almost nothing. On the way back each one is added to the next bigger: a strong glow near
// the light and a faint wide one. compose_ps.hlsl puts the result over the scene.

#define BLOOM_BRIGHT 0 // the scene -> half size, only what is over white
#define BLOOM_DOWN   1 // -> half the size
#define BLOOM_UP     2 // -> twice the size, added to what is there (blend state)

Texture2D    Source      : register(t0);
SamplerState LinearClamp : register(s0); // between 4 pixels it gives their average

cbuffer BloomBuffer : register(b0)
{
    float2 texel; // size of a pixel of Source, in uv
    int    mode;
    float  strength; // compose_ps.hlsl
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float3 OverWhite(float3 color)
{
    // How much its brightest channel is over white, with the colour of the whole: cutting each channel on its own, the
    // glow of a pink neon would be red.
    float brightest = max(color.r, max(color.g, color.b));
    color *= max(brightest - 1.0f, 0.0f) / max(brightest, 1.0f);
    return min(color, 64.0f); // a top: one absurdly bright pixel must not cover the screen
}

float4 main(PS_IN input) : SV_TARGET
{
    float3 sum = 0.0f;
    if(mode == BLOOM_UP)
    {
        // 3x3 with the middle weighing more: smooth, without squares.
        for(int y = -1; y <= 1; ++y)
        {
            for(int x = -1; x <= 1; ++x)
            {
                float weight = (2 - abs(x)) * (2 - abs(y)) / 16.0f;
                sum += Source.SampleLevel(LinearClamp, input.uv + float2(x, y) * texel, 0).rgb * weight;
            }
        }
        return float4(sum, 1.0f);
    }

    // 4 samples, each the average of 4 pixels.
    for(int corner = 0; corner < 4; ++corner)
    {
        float2 offset = float2((corner & 1) ? 1.0f : -1.0f, (corner & 2) ? 1.0f : -1.0f) * texel;
        float3 color = Source.SampleLevel(LinearClamp, input.uv + offset, 0).rgb;
        sum += (mode == BLOOM_BRIGHT) ? OverWhite(color) : color;
    }
    return float4(sum * 0.25f, 1.0f);
}
