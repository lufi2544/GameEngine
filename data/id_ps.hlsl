// ID buffer: every pixel stores the id of the entity drawn there (R32_UINT image, 0 = nothing).
// An integer, never blended or filtered: mixing two ids would give the id of somebody else.

cbuffer IdBuffer : register(b2)
{
    uint entity_id;
};

uint main(float4 pos : SV_POSITION) : SV_TARGET
{
    return entity_id;
}
