// The twin of ../id_ps.hlsl.
//
// ID buffer: every pixel stores the id of the entity drawn there (an R32UI image, 0 = nothing).
// An integer, never blended or filtered: mixing two ids would give the id of somebody else.

layout(std140, binding = 2) uniform IdBuffer
{
    uint entity_id;
};

layout(location = 0) out uint out_id;

void main()
{
    out_id = entity_id;
}
