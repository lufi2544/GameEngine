// ID view (F2 / --view ids): the ID buffer shown with a flat colour per entity. 0 (nothing) is black. The colour comes from
// a hash of the id: always the same for the same id, and neighbour ids get very different colours. The twin of id_view_ps.hlsl.

#include "common.metali"

fragment float4 id_view_ps(fullscreen_out_t input [[stage_in]], texture2d<uint> id_texture [[texture(0)]])
{
    uint id = id_texture.read(uint2(input.pos.xy)).r;
    if(id == 0)
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }

    // The ids are handles (actor.h): the colour is of the slot, the low 12 bits (ACTOR_HANDLE_SLOT_BITS), + 1 so the first
    // one is not 0. The same actor keeps its colour whatever its version.
    uint key = (id & 0xFFFu) + 1u;

    // Integer hash (Knuth's multiplicative + a xorshift) -> 3 bytes, kept away from black.
    uint h = key * 2654435761u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    float3 c = float3(h & 255, (h >> 8) & 255, (h >> 16) & 255) / 255.0f;
    return float4(0.15f + 0.85f * c, 1.0f);
}
