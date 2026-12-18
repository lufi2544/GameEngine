// A mesh: its texture times the light that reaches each pixel (the ambient of the level + every light in reach), plus
// the light it gives off by itself (emissive, where the texture's alpha says so: the tube of a sign, not its frame).
// The result can be brighter than white: the scene image is HDR and what is over white glows (bloom_ps.hlsl).

#include "shadows.hlsli"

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
};

cbuffer LightBuffer : register(b3)
{
    float3  ambient;         // linear
    uint    light_count;
    float3  camera_forward;  // where the camera looks: the same for every pixel (orthographic)
    uint    shadow_count;    // the first lights of the list, each with the shadow map of its place in it
    light_t lights[MAX_LIGHTS];
};

Texture2D Texture0 : register(t0);
SamplerState Sampler0 : register(s0);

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

    float4 surface = Texture0.Sample(Sampler0, input.uv);
    return float4(surface.rgb * (light + emissive * surface.a), 1.0f);
}
