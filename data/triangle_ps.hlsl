// A mesh: its texture times the light that reaches each pixel (the ambient of the level + every light in reach), plus
// the light it gives off by itself (emissive, where the texture's alpha says so: the tube of a sign, not its frame).
// What is painted on it changes its surface before the light (addons.hlsli), and water also reflects the scene (WetSurface).
// The result can be brighter than white: the scene image is HDR and what is over white glows (bloom_ps.hlsl).

#include "shadows.hlsli"
#include "noise.hlsli"
#include "addons.hlsli"

#define MAX_LIGHTS 64 // light.h
#define SHADOW_SOFTNESS 0.04f // world units between the points that make the edge of a shadow soft

struct light_t
{
    float3 position; // world
    float  radius;
    float3 color;    // linear, with the intensity in it
    float  light_t_padding;
};

cbuffer DebugBuffer : register(b1)
{
    float4 debugColor;
    int    useDebugColor;
    float  emissive;
    float  wetness; // 0 = dry
    uint   addon_count; // addons.hlsli
};

cbuffer LightBuffer : register(b3)
{
    float3  ambient;         // linear
    uint    light_count;
    float3  camera_forward;  // where the camera looks: the same for every pixel (orthographic)
    uint    shadow_count;    // the first lights of the list, each with the shadow map of its place in it
    float2  one_over_window;       // from a pixel to 0..1
    float   one_over_view_height;  // from world units to 0..1 of the height of the window
    float   reflection_pixels;     // of the reflection, in a world unit; 0 = there is none
    light_t lights[MAX_LIGHTS];
};

Texture2D Texture0 : register(t0);
SamplerState Sampler0 : register(s0);
Texture2D    Reflection  : register(t1); // the scene upside down (RenderReflection), with mipmaps
SamplerState LinearClamp : register(s1);

#define PUDDLE_SIZE        2.2f  // world units, more or less
#define PUDDLE_REFLECTION  0.8f  // of what is over it
#define PUDDLE_DARKENING   0.6f  // how much of its own colour the ground loses under water
#define DAMP_REFLECTION    0.28f
#define DAMP_DARKENING     0.25f
#define DAMP_BLUR          0.10f // world units
#define DAMP_SMEAR         0.9f  // world units: rough wet ground stretches the lights towards whoever looks at them
#define DAMP_SAMPLES       6

// A surface with water on it: puddles are a mirror, the rest of the wet part a blurry and weak one. wetness is the water
// of the whole ground, in its one mirror (y = 0); surface.water, what is painted on it, that can be anywhere: out of the
// mirror it is only darker.
float3 WetSurface(float3 dry, surface_t surface, float2 pixel, float3 world_pos, float3 normal)
{
    float in_mirror = saturate((normal.y - 0.9f) * 20.0f) * saturate(2.0f - abs(world_pos.y) * 100.0f);
    in_mirror = (reflection_pixels > 0.0f) ? in_mirror : 0.0f; // it was not drawn this frame
    float puddle = NoisePatches(wetness, world_pos.xz / PUDDLE_SIZE + 37.0f, 0.05f) * in_mirror;
    float damp = saturate(wetness * 3.0f) * in_mirror;
    [branch]
    if(surface.water > 0.0f)
    {
        puddle = max(puddle, NoisePatches(surface.water, surface.water_where / PUDDLE_SIZE + 37.0f, 0.05f));
        damp = max(damp, saturate(surface.water * 3.0f));
    }

    float3 sharp = 0.0f;
    float3 smeared = 0.0f;
    [branch]
    if(in_mirror > 0.0f)
    {
        // One pixel of the reflection further down: right where a wall meets the ground, its own pixel still has some of
        // the inside of the wall (a dotted line along it).
        float2 uv = pixel * one_over_window;
        uv.y += one_over_view_height / reflection_pixels;
        sharp = Reflection.SampleLevel(LinearClamp, uv, 0.8f).rgb; // a little blurry: it has no anti aliasing

        float blur_level = max(log2(DAMP_BLUR * reflection_pixels), 0.0f);
        for(int idx = 0; idx < DAMP_SAMPLES; ++idx)
        {
            float along = ((float)idx + 0.5f) / DAMP_SAMPLES - 0.5f;
            smeared += Reflection.SampleLevel(LinearClamp, uv + float2(0.0f, along * DAMP_SMEAR * one_over_view_height), blur_level).rgb;
        }
        smeared /= DAMP_SAMPLES;
    }

    float3 damp_ground = dry * (1.0f - DAMP_DARKENING * damp) + smeared * (DAMP_REFLECTION * damp);
    float3 water = dry * (1.0f - PUDDLE_DARKENING) + sharp * PUDDLE_REFLECTION;
    return lerp(damp_ground, water, puddle);
}

// What a light gives to a point with this normal. 1 at the light, smoothly 0 at its radius (LightFalloff in light.cpp);
// facing it all of it, edge on or from behind nothing.
float LightAmount(light_t light, float3 world_pos, float3 normal)
{
    float3 to_light = light.position - world_pos;
    float  distance_squared = dot(to_light, to_light);
    float  falloff = saturate(1.0f - distance_squared / (light.radius * light.radius));
    float  facing = saturate(dot(normal, to_light) / sqrt(max(distance_squared, 0.000001f)));
    return falloff * falloff * facing;
}

// How much of a light gets to this pixel: the average of 9 points around it. They are on the surface itself, so a surface
// does not shadow itself however it is tilted.
float LightVisibility(uint shadow, float3 world_pos, float3 normal)
{
    float3 side = normalize(cross(normal, (abs(normal.y) < 0.9f) ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f)));
    float3 other = cross(normal, side);
    float3 middle = world_pos + normal * 0.03f; // off the surface
    float visible = 0.0f;
    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            float3 where = middle + (side * x + other * y) * SHADOW_SOFTNESS;
            visible += ShadowVisibility(shadow, lights[shadow].position, lights[shadow].radius, where, 0.02f);
        }
    }
    return visible / 9.0f;
}

struct PS_IN
{
    float4 pos       : SV_POSITION;
    float4 color     : COLOR;
    float2 uv        : TEXCOORD0;
    float3 world_pos : TEXCOORD1;
};

float4 main(PS_IN input) : SV_TARGET
{
    if(useDebugColor != 0)
    {
        return debugColor;
    }

    // Where the surface faces, from where its neighbour pixels are in the world: the meshes have no normals. It is the
    // triangle's, so a curved model shows its flat faces. What is seen always faces the camera.
    float3 normal = normalize(cross(ddx(input.world_pos), ddy(input.world_pos)));
    if(dot(normal, camera_forward) > 0.0f)
    {
        normal = -normal;
    }

    float3 light = ambient;
    // Two loops: the shadows inside the loop of every light made the whole frame 8 times slower in the GPU, even in a level
    // without any (measured: 0.2 -> 1.7 ms).
    for(uint shadow = 0; shadow < shadow_count; ++shadow)
    {
        float amount = LightAmount(lights[shadow], input.world_pos, normal);
        [branch]
        if(amount > 0.0f)
        {
            light += lights[shadow].color * (amount * LightVisibility(shadow, input.world_pos, normal));
        }
    }
    for(uint idx = shadow_count; idx < light_count; ++idx)
    {
        light += lights[idx].color * LightAmount(lights[idx], input.world_pos, normal);
    }

    float4 texel = Texture0.Sample(Sampler0, input.uv);
    surface_t surface;
    surface.color = texel.rgb;
    surface.emissive = emissive * texel.a;
    surface.water = 0.0f;
    surface.water_where = 0.0f;
    [branch]
    if(addon_count > 0)
    {
        ApplyAddons(surface, addon_count, input.world_pos, normal, LinearClamp);
    }

    float3 color = surface.color * (light + surface.emissive);
    [branch]
    if((wetness > 0.0f) || (surface.water > 0.0f))
    {
        color = WetSurface(color, surface, input.pos.xy, input.world_pos, normal);
    }
    return float4(color, 1.0f);
}
