// The twin of ../ui_vs.hlsl.
//
// UI (ui_draw.h): 2D quads in screen pixels, origin top left, drawn on top of everything.

layout(std140, binding = 8) uniform UIBuffer
{
    vec2 screen_size; // pixels of the image drawn into
    vec2 padding;
};

layout(location = 0) in vec2 in_pos; // pixels
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_color; // the sRGB bytes written by the engine, as 0..1

layout(location = 0) out vec2 out_uv;
layout(location = 1) out vec4 out_color;

// sRGB value -> linear light: the image is an sRGB texture, it encodes the value back when storing it, so the colour
// written in code is the colour in the screenshot.
vec3 SRGBToLinear(vec3 c)
{
    return mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, lessThanEqual(c, vec3(0.04045)));
}

void main()
{
    // Pixels -> clip space: x 0..width -> -1..1, y 0..height -> 1..-1 (pixels grow down, clip space grows up).
    // A quad on whole pixel coordinates covers exactly those pixels (the GPU looks at their centres, at .5).
    gl_Position = vec4(in_pos.x / screen_size.x * 2.0 - 1.0, 1.0 - in_pos.y / screen_size.y * 2.0, 0.0, 1.0);
    out_uv = in_uv;
    out_color = vec4(SRGBToLinear(in_color.rgb), in_color.a);
}
