// ID buffer: every pixel stores the id of the entity drawn there (R32Uint image, 0 = nothing).
// An integer, never blended or filtered: mixing two ids would give the id of somebody else. The twin of id_ps.hlsl.

#include "common.metali"

fragment uint id_ps(float4 pos [[position]], constant id_buffer_t &b [[buffer(2)]])
{
    return b.entity_id;
}
