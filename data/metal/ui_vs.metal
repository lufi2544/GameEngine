// UI (ui_draw.h): 2D quads in screen pixels, origin top left, drawn on top of everything. The twin of ui_vs.hlsl.

#include "common.metali"

struct ui_buffer_t // constant_buffer_ui
{
    float2 screen_size; // pixels of the image drawn into
    float2 padding;
};

struct ui_vertex_in_t
{
    float2 pos   [[attribute(0)]]; // pixels
    float2 uv    [[attribute(1)]];
    float4 color [[attribute(2)]]; // 4 bytes: the sRGB bytes written by the engine, as 0..1
};

struct ui_vertex_out_t
{
    float4 pos   [[position]];
    float2 uv    [[user(uv)]];
    float4 color [[user(color)]];
};

vertex ui_vertex_out_t ui_vs(ui_vertex_in_t input [[stage_in]], constant ui_buffer_t &b [[buffer(1)]])
{
    ui_vertex_out_t o;
    // Pixels -> clip space: x 0..width -> -1..1, y 0..height -> 1..-1 (pixels grow down, clip space grows up).
    // A quad on whole pixel coordinates covers exactly those pixels (pixel centres are at .5, as in D3D11).
    o.pos = float4(input.pos.x / b.screen_size.x * 2.0f - 1.0f, 1.0f - input.pos.y / b.screen_size.y * 2.0f, 0.0f, 1.0f);
    o.uv = input.uv;
    o.color = float4(SRGBToLinear(input.color.rgb), input.color.a);
    return o;
}
