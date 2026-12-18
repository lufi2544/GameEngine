// What is painted on a mesh with the editor's brush (addon.h): each addon is a mask, that says how much there is at each
// point, and an effect, that says what it does to the surface. Needs noise.hlsli.
//
// A new effect: its number, its function, its case in ApplyAddons, and its row in k_addon_effects (addon.cpp).

#define ADDONS_PER_ACTOR 4 // addon.h

#define ADDON_WATER 0 // enum_addon_effect
#define ADDON_BLOOD 1

struct addon_t
{
    float4 row_x;     // world -> the actor's axes, where its strokes are
    float4 row_z;
    float  half_size; // the mask covers from -half_size to half_size
    float  strength;
    uint   effect;
    uint   mask;      // which image
};

cbuffer AddonBuffer : register(b4)
{
    addon_t addons[ADDONS_PER_ACTOR];
};

Texture2DArray AddonMasks : register(t4);

// What the effects change, before the light.
struct surface_t
{
    float3 color;
    float  emissive;    // the light it gives off, times color
    float  water;       // 0..1, as wetness
    float2 water_where; // for its puddles: in the actor's axes, so they go with it
};

#define BLOOD_SIZE  0.22f // world units, more or less, of the pieces its edge breaks into
#define BLOOD_COLOR float3(0.20f, 0.004f, 0.006f) // linear

void AddonWater(inout surface_t surface, float amount, float2 where)
{
    if(amount > surface.water)
    {
        surface.water = amount;
        surface.water_where = where;
    }
}

void AddonBlood(inout surface_t surface, float amount, float2 where)
{
    float there = NoisePatches(amount, where / BLOOD_SIZE + 11.0f, 0.12f);
    // Thin at the edge, where what is under it still shows, and dark where it is deep.
    float3 blood = BLOOD_COLOR * lerp(1.3f, 0.5f, amount) + surface.color * 0.05f;
    surface.color = lerp(surface.color, blood, there * lerp(0.8f, 1.0f, amount));
    surface.emissive *= 1.0f - there;
}

void ApplyAddons(inout surface_t surface, uint count, float3 world_pos, float3 normal, SamplerState linear_clamp)
{
    float up = saturate((normal.y - 0.5f) * 5.0f); // only on what looks up: it was painted from above
    for(uint idx = 0; idx < count; ++idx)
    {
        addon_t addon = addons[idx];
        float2 where = float2(dot(addon.row_x, float4(world_pos, 1.0f)), dot(addon.row_z, float4(world_pos, 1.0f)));
        float2 uv = where / (2.0f * addon.half_size) + 0.5f;
        float inside = (all(uv > 0.0f) && all(uv < 1.0f)) ? up : 0.0f;
        float amount = AddonMasks.SampleLevel(linear_clamp, float3(uv, (float)addon.mask), 0.0f).r * addon.strength * inside;
        [branch]
        if(amount > 0.0f)
        {
            if(addon.effect == ADDON_WATER)
            {
                AddonWater(surface, amount, where);
            }
            else if(addon.effect == ADDON_BLOOD)
            {
                AddonBlood(surface, amount, where);
            }
        }
    }
}
