// Selection outline: a fullscreen pass over the scene that reads the ID buffer. A pixel that is NOT the selected
// entity but has a selected pixel within `radius` pixels is part of the outline. So the line is drawn just outside
// the visible silhouette, and only around the parts not hidden by something in front (the ID buffer has depth).

Texture2D<uint> IdTexture : register(t0);

cbuffer OutlineBuffer : register(b0)
{
    uint   selected_id;
    float  radius;     // pixels
    float2 padding;
    float4 color;      // sRGB values, converted below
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
    if(IdTexture.Load(int3(pixel, 0)) == selected_id)
    {
        discard; // inside the selected entity: the outline goes around it, not over it
    }

    int reach = (int)ceil(radius);
    for(int dy = -reach; dy <= reach; ++dy)
    {
        for(int dx = -reach; dx <= reach; ++dx)
        {
            // A round brush: the corners of the square would make the outline blocky at the corners.
            if((float)(dx * dx + dy * dy) <= radius * radius)
            {
                // Load outside the image returns 0, never the selected id.
                if(IdTexture.Load(int3(pixel + int2(dx, dy), 0)) == selected_id)
                {
                    return float4(SRGBToLinear(color.rgb), 1.0f);
                }
            }
        }
    }
    discard;
    return float4(0.0f, 0.0f, 0.0f, 0.0f);
}
