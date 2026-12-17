// Selection outline: a fullscreen pass over the scene. A pixel outside the selected entity with a pixel of it within
// `radius` pixels is part of the outline: a line just outside its silhouette.
//
// The silhouette is the WHOLE entity (SelectionDepth: drawn alone, nothing hides it), so what stands on it (crates on
// a selected floor) does not draw lines inside it: only the outer contour. And the line is not drawn over something
// clearly in front of the entity (a crate hiding part of a selected character): there the visible depth
// (SceneDepth, the ID pass) is nearer than the entity's by more than depth_tolerance.

Texture2D<float> SelectionDepth : register(t0); // nearest depth of the selected entity, 1 = it is not there
Texture2D<float> SceneDepth     : register(t1); // depth of what is visible at each pixel

cbuffer OutlineBuffer : register(b0)
{
    float  radius;          // pixels
    float  depth_tolerance; // depth units
    uint2  size;            // of both images
    float4 color;           // sRGB values, converted below
};

float3 SRGBToLinear(float3 c)
{
    return (c <= 0.04045f) ? (c / 12.92f) : pow((c + 0.055f) / 1.055f, 2.4f);
}

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float4 main(PS_IN input) : SV_TARGET
{
    int2 pixel = int2(input.pos.xy);
    if(SelectionDepth.Load(int3(pixel, 0)) < 1.0f)
    {
        discard; // inside the selected entity: the outline goes around it, not over it
    }

    // The nearest depth of the selected entity around this pixel.
    float nearest = 1.0f;
    int reach = (int)ceil(radius);
    for(int dy = -reach; dy <= reach; ++dy)
    {
        for(int dx = -reach; dx <= reach; ++dx)
        {
            // A round brush: the corners of the square would make the outline blocky at the corners.
            int2 neighbour = pixel + int2(dx, dy);
            bool b_inside = all(neighbour >= 0) && all(neighbour < (int2)size); // Load outside the image gives 0: "the entity, very near"
            if(b_inside && ((float)(dx * dx + dy * dy) <= radius * radius))
            {
                nearest = min(nearest, SelectionDepth.Load(int3(neighbour, 0)));
            }
        }
    }
    if(nearest >= 1.0f)
    {
        discard; // the entity is not near this pixel
    }

    if(SceneDepth.Load(int3(pixel, 0)) + depth_tolerance < nearest)
    {
        discard; // something in front of the entity covers this pixel
    }
    return float4(SRGBToLinear(color.rgb), 1.0f);
}
