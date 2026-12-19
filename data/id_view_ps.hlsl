// ID view (F2 / --view ids): the ID buffer shown with a flat colour per entity, to see what the renderer thinks each
// pixel belongs to. 0 (nothing) is black. The colour comes from a hash of the id: always the same for the same id,
// and neighbour ids (3, 4) get very different colours.

Texture2D<uint> IdTexture : register(t0);

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float4 main(PS_IN input) : SV_TARGET
{
    uint id = IdTexture.Load(int3(int2(input.pos.xy), 0));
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
