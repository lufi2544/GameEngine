// UI (ui_draw.h): 2D quads in screen pixels, origin top left, drawn on top of everything.

cbuffer UIBuffer : register(b0)
{
    float2 screen_size; // pixels of the image drawn into
    float2 padding;
};

struct VS_IN
{
    float2 pos   : POSITION; // pixels
    float2 uv    : TEXCOORD0;
    float4 color : COLOR;    // R8G8B8A8_UNORM: the sRGB bytes written by the engine, as 0..1
};

struct VS_OUT
{
    float4 pos   : SV_POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR;
};

// sRGB value -> linear light: the image is an sRGB texture, it encodes the value back when storing it, so the colour
// written in code is the colour in the screenshot.
float3 SRGBToLinear(float3 c)
{
    return (c <= 0.04045f) ? (c / 12.92f) : pow((c + 0.055f) / 1.055f, 2.4f);
}

VS_OUT main(VS_IN input)
{
    VS_OUT o;
    // Pixels -> clip space: x 0..width -> -1..1, y 0..height -> 1..-1 (pixels grow down, clip space grows up).
    // A quad on whole pixel coordinates covers exactly those pixels (D3D samples pixel centres, at .5).
    o.pos = float4(input.pos.x / screen_size.x * 2.0f - 1.0f, 1.0f - input.pos.y / screen_size.y * 2.0f, 0.0f, 1.0f);
    o.uv = input.uv;
    o.color = float4(SRGBToLinear(input.color.rgb), input.color.a);
    return o;
}
