// The twin of ../outline_ps.hlsl.
//
// Selection outline: a fullscreen pass over the scene. A pixel outside the selected entity with a pixel of it within
// `radius` pixels is part of the outline: a line just outside its silhouette.
//
// The silhouette is the WHOLE entity (SelectionDepth: drawn alone, nothing hides it), so what stands on it (crates on
// a selected floor) does not draw lines inside it: only the outer contour. And the line is not drawn over something
// clearly in front of the entity (a crate hiding part of a selected character): there the visible depth
// (SceneDepth, the ID pass) is nearer than the entity's by more than depth_tolerance.

layout(binding = 0) uniform sampler2D SelectionDepth; // nearest depth of the selected entity, 1 = it is not there
layout(binding = 1) uniform sampler2D SceneDepth;     // depth of what is visible at each pixel

layout(std140, binding = 9) uniform OutlineBuffer
{
    float radius;          // pixels
    float depth_tolerance; // depth units
    uvec2 size;            // of both images
    vec4  color;           // sRGB values, converted below
};

layout(location = 0) out vec4 out_color;

vec3 SRGBToLinear(vec3 c)
{
    return mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, lessThanEqual(c, vec3(0.04045)));
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    if(texelFetch(SelectionDepth, pixel, 0).r < 1.0)
    {
        discard; // inside the selected entity: the outline goes around it, not over it
    }

    // The nearest depth of the selected entity around this pixel.
    float nearest = 1.0;
    int reach = int(ceil(radius));
    for(int dy = -reach; dy <= reach; ++dy)
    {
        for(int dx = -reach; dx <= reach; ++dx)
        {
            // A round brush: the corners of the square would make the outline blocky at the corners.
            ivec2 neighbour = pixel + ivec2(dx, dy);
            bool b_inside = all(greaterThanEqual(neighbour, ivec2(0))) && all(lessThan(neighbour, ivec2(size))); // outside the image what is read is not defined
            if(b_inside && (float(dx * dx + dy * dy) <= radius * radius))
            {
                nearest = min(nearest, texelFetch(SelectionDepth, neighbour, 0).r);
            }
        }
    }
    if(nearest >= 1.0)
    {
        discard; // the entity is not near this pixel
    }

    if(texelFetch(SceneDepth, pixel, 0).r + depth_tolerance < nearest)
    {
        discard; // something in front of the entity covers this pixel
    }
    out_color = vec4(SRGBToLinear(color.rgb), 1.0);
}
