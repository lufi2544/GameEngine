// A mesh: its texture times the light that reaches each pixel (the ambient of the level + every light in reach), plus
// the light it gives off by itself (emissive, where the texture's alpha says so: the tube of a sign, not its frame).
// What is painted on it changes its surface before the light (addons.metali), and water also reflects the scene (WetSurface).
// The result can be brighter than white: the scene image is HDR and what is over white glows (bloom_ps). The twin of
// triangle_ps.hlsl.

#include "common.metali"
#include "shadows.metali"
#include "noise.metali"
#include "addons.metali"

#define MAX_LIGHTS 64 // light.h
#define SHADOW_SOFTNESS 0.04f // world units between the points that make the edge of a shadow soft

struct light_t // constant_buffer_light
{
    packed_float3 position; // world
    float         radius;
    packed_float3 color;    // linear, with the intensity in it
    float         light_t_padding;
};

struct debug_buffer_t // constant_buffer_debug
{
    float4 debugColor;
    int    useDebugColor;
    float  emissive;
    float  wetness; // 0 = dry
    uint   addon_count; // addons.metali
};

struct light_buffer_t // constant_buffer_lighting
{
    packed_float3 ambient;         // linear
    uint          light_count;
    packed_float3 camera_forward;  // where the camera looks: the same for every pixel (orthographic)
    uint          shadow_count;    // the first lights of the list, each with the shadow map of its place in it
    float2        one_over_window;       // from a pixel to 0..1
    float         one_over_view_height;  // from world units to 0..1 of the height of the window
    float         reflection_pixels;     // of the reflection, in a world unit; 0 = there is none
    light_t       lights[MAX_LIGHTS];
};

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
inline float3 WetSurface(float3 dry, surface_t surface, float2 pixel, float3 world_pos, float3 normal, float wetness,
                         constant light_buffer_t &l, texture2d<float> reflection)
{
    float in_mirror = saturate((normal.y - 0.9f) * 20.0f) * saturate(2.0f - abs(world_pos.y) * 100.0f);
    in_mirror = (l.reflection_pixels > 0.0f) ? in_mirror : 0.0f; // it was not drawn this frame
    float puddle = NoisePatches(wetness, world_pos.xz / PUDDLE_SIZE + 37.0f, 0.05f) * in_mirror;
    float damp = saturate(wetness * 3.0f) * in_mirror;
    if(surface.water > 0.0f)
    {
        puddle = max(puddle, NoisePatches(surface.water, surface.water_where / PUDDLE_SIZE + 37.0f, 0.05f));
        damp = max(damp, saturate(surface.water * 3.0f));
    }

    float3 sharp = 0.0f;
    float3 smeared = 0.0f;
    if(in_mirror > 0.0f)
    {
        // One pixel of the reflection further down: right where a wall meets the ground, its own pixel still has some of
        // the inside of the wall (a dotted line along it).
        float2 uv = pixel * l.one_over_window;
        uv.y += l.one_over_view_height / l.reflection_pixels;
        sharp = reflection.sample(k_sampler_linear_clamp, uv, level(0.8f)).rgb; // a little blurry: it has no anti aliasing

        float blur_level = max(log2(DAMP_BLUR * l.reflection_pixels), 0.0f);
        for(int idx = 0; idx < DAMP_SAMPLES; ++idx)
        {
            float along = ((float)idx + 0.5f) / DAMP_SAMPLES - 0.5f;
            float2 at = uv + float2(0.0f, along * DAMP_SMEAR * l.one_over_view_height);
            smeared += reflection.sample(k_sampler_linear_clamp, at, level(blur_level)).rgb;
        }
        smeared /= DAMP_SAMPLES;
    }

    float3 damp_ground = dry * (1.0f - DAMP_DARKENING * damp) + smeared * (DAMP_REFLECTION * damp);
    float3 water = dry * (1.0f - PUDDLE_DARKENING) + sharp * PUDDLE_REFLECTION;
    return mix(damp_ground, water, puddle);
}

// What a light gives to a point with this normal. 1 at the light, smoothly 0 at its radius (LightFalloff in light.cpp);
// facing it all of it, edge on or from behind nothing.
inline float LightAmount(light_t light, float3 world_pos, float3 normal)
{
    float3 to_light = float3(light.position) - world_pos;
    float  distance_squared = dot(to_light, to_light);
    float  falloff = saturate(1.0f - distance_squared / (light.radius * light.radius));
    float  facing = saturate(dot(normal, to_light) / sqrt(max(distance_squared, 0.000001f)));
    return falloff * falloff * facing;
}

// How much of a light gets to this pixel: the average of 9 points around it. They are on the surface itself, so a surface
// does not shadow itself however it is tilted.
inline float LightVisibility(uint shadow, float3 world_pos, float3 normal, constant light_buffer_t &l,
                             depthcube_array<float> shadow_maps)
{
    float3 side = normalize(cross(normal, (abs(normal.y) < 0.9f) ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f)));
    float3 other = cross(normal, side);
    float3 middle = world_pos + normal * 0.03f; // off the surface
    float visible = 0.0f;
    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            float3 where = middle + (side * (float)x + other * (float)y) * SHADOW_SOFTNESS;
            visible += ShadowVisibility(shadow_maps, shadow, float3(l.lights[shadow].position), l.lights[shadow].radius,
                                        where, 0.02f);
        }
    }
    return visible / 9.0f;
}

fragment float4 triangle_ps(mesh_pixel_in_t input [[stage_in]],
                            constant debug_buffer_t &d [[buffer(1)]],
                            constant light_buffer_t &l [[buffer(3)]],
                            constant addon_buffer_t &a [[buffer(4)]],
                            texture2d<float> texture0 [[texture(0)]],
                            texture2d<float> reflection [[texture(1)]],
                            depthcube_array<float> shadow_maps [[texture(3)]],
                            texture2d_array<float> addon_masks [[texture(4)]])
{
    if(d.useDebugColor != 0)
    {
        return d.debugColor;
    }

    // Where the surface faces, from where its neighbour pixels are in the world: the meshes have no normals. It is the
    // triangle's, so a curved model shows its flat faces. What is seen always faces the camera.
    // Metal's y of the pixels grows down like D3D11's: the same cross product gives the same side.
    float3 normal = normalize(cross(dfdx(input.world_pos), dfdy(input.world_pos)));
    if(dot(normal, float3(l.camera_forward)) > 0.0f)
    {
        normal = -normal;
    }

    float3 light = float3(l.ambient);
    // Two loops: the shadows inside the loop of every light made the whole frame 8 times slower in the GPU, even in a level
    // without any (measured on D3D11: 0.2 -> 1.7 ms).
    for(uint shadow = 0; shadow < l.shadow_count; ++shadow)
    {
        float amount = LightAmount(l.lights[shadow], input.world_pos, normal);
        if(amount > 0.0f)
        {
            light += float3(l.lights[shadow].color) * (amount * LightVisibility(shadow, input.world_pos, normal, l, shadow_maps));
        }
    }
    for(uint idx = l.shadow_count; idx < l.light_count; ++idx)
    {
        light += float3(l.lights[idx].color) * LightAmount(l.lights[idx], input.world_pos, normal);
    }

    float4 texel = texture0.sample(k_sampler_world, input.uv);
    surface_t surface;
    surface.color = texel.rgb;
    surface.emissive = d.emissive * texel.a;
    surface.water = 0.0f;
    surface.water_where = 0.0f;
    if(d.addon_count > 0)
    {
        ApplyAddons(surface, a, addon_masks, d.addon_count, input.world_pos, normal);
    }

    float3 color = surface.color * (light + surface.emissive);
    if((d.wetness > 0.0f) || (surface.water > 0.0f))
    {
        color = WetSurface(color, surface, input.pos.xy, input.world_pos, normal, d.wetness, l, reflection);
    }
    return float4(color, 1.0f);
}
