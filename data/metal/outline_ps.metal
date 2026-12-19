// Selection outline: a fullscreen pass over the scene. A pixel outside the selected entity with a pixel of it within
// `radius` pixels is part of the outline: a line just outside its silhouette. The twin of outline_ps.hlsl (it says why).

#include "common.metali"

struct outline_buffer_t // constant_buffer_outline
{
    float  radius;          // pixels
    float  depth_tolerance; // depth units
    uint2  size;            // of both images
    float4 color;           // sRGB values, converted below
};

fragment float4 outline_ps(fullscreen_out_t input [[stage_in]],
                           depth2d<float> selection_depth [[texture(0)]], // nearest depth of the selected entity, 1 = not there
                           depth2d<float> scene_depth [[texture(1)]],     // depth of what is visible at each pixel
                           constant outline_buffer_t &b [[buffer(0)]])
{
    int2 pixel = int2(input.pos.xy);
    if(selection_depth.read(uint2(pixel)) < 1.0f)
    {
        discard_fragment(); // inside the selected entity: the outline goes around it, not over it
    }

    // The nearest depth of the selected entity around this pixel.
    float nearest = 1.0f;
    int reach = (int)ceil(b.radius);
    for(int dy = -reach; dy <= reach; ++dy)
    {
        for(int dx = -reach; dx <= reach; ++dx)
        {
            // A round brush: the corners of the square would make the outline blocky at the corners.
            int2 neighbour = pixel + int2(dx, dy);
            bool b_inside = all(neighbour >= 0) && all(neighbour < int2(b.size)); // outside the image is not read
            if(b_inside && ((float)(dx * dx + dy * dy) <= b.radius * b.radius))
            {
                nearest = min(nearest, selection_depth.read(uint2(neighbour)));
            }
        }
    }
    if(nearest >= 1.0f)
    {
        discard_fragment(); // the entity is not near this pixel
    }

    if(scene_depth.read(uint2(pixel)) + b.depth_tolerance < nearest)
    {
        discard_fragment(); // something in front of the entity covers this pixel
    }
    return float4(SRGBToLinear(b.color.rgb), 1.0f);
}
