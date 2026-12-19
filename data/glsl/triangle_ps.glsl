// The twin of ../triangle_ps.hlsl. Needs shadows.glsli, noise.glsli and addons.glsli.
//
// A mesh: its texture times the light that reaches each pixel (the ambient of the level + every light in reach), plus
// the light it gives off by itself (emissive, where the texture's alpha says so: the tube of a sign, not its frame).
// What is painted on it changes its surface before the light (addons.glsli), and water also reflects the scene (WetSurface).
// The result can be brighter than white: the scene image is HDR and what is over white glows (bloom_ps.glsl).

#define MAX_LIGHTS 64 // light.h
#define SHADOW_SOFTNESS 0.04 // world units between the points that make the edge of a shadow soft

struct light_t
{
    vec3  position; // world
    float radius;
    vec3  color;    // linear, with the intensity in it
    float light_t_padding;
};

layout(std140, binding = 1) uniform DebugBuffer
{
    vec4  debugColor;
    int   useDebugColor;
    float emissive;
    float wetness; // 0 = dry
    uint  addon_count; // addons.glsli
};

layout(std140, binding = 3) uniform LightBuffer
{
    vec3    ambient;         // linear
    uint    light_count;
    vec3    camera_forward;  // where the camera looks: the same for every pixel (orthographic)
    uint    shadow_count;    // the first lights of the list, each with the shadow map of its place in it
    vec2    one_over_window;       // from a pixel to 0..1
    float   one_over_view_height;  // from world units to 0..1 of the height of the window
    float   reflection_pixels;     // of the reflection, in a world unit; 0 = there is none
    light_t lights[MAX_LIGHTS];
};

layout(binding = 0) uniform sampler2D Texture0;
layout(binding = 1) uniform sampler2D Reflection; // the scene upside down (RenderReflection), with mipmaps

layout(location = 0) in vec2 in_uv;
layout(location = 1) in vec3 in_world_pos;
layout(location = 0) out vec4 out_color;

#define PUDDLE_SIZE        2.2  // world units, more or less
#define PUDDLE_REFLECTION  0.8  // of what is over it
#define PUDDLE_DARKENING   0.6  // how much of its own colour the ground loses under water
#define DAMP_REFLECTION    0.28
#define DAMP_DARKENING     0.25
#define DAMP_BLUR          0.10 // world units
#define DAMP_SMEAR         0.9  // world units: rough wet ground stretches the lights towards whoever looks at them
#define DAMP_SAMPLES       6

float Saturate(float value)
{
    return clamp(value, 0.0, 1.0);
}

// A surface with water on it: puddles are a mirror, the rest of the wet part a blurry and weak one. wetness is the water
// of the whole ground, in its one mirror (y = 0); surface.water, what is painted on it, that can be anywhere: out of the
// mirror it is only darker.
vec3 WetSurface(vec3 dry, surface_t surface, vec2 pixel, vec3 world_pos, vec3 normal)
{
    float in_mirror = Saturate((normal.y - 0.9) * 20.0) * Saturate(2.0 - abs(world_pos.y) * 100.0);
    in_mirror = (reflection_pixels > 0.0) ? in_mirror : 0.0; // it was not drawn this frame
    float puddle = NoisePatches(wetness, world_pos.xz / PUDDLE_SIZE + 37.0, 0.05) * in_mirror;
    float damp = Saturate(wetness * 3.0) * in_mirror;
    if(surface.water > 0.0)
    {
        puddle = max(puddle, NoisePatches(surface.water, surface.water_where / PUDDLE_SIZE + 37.0, 0.05));
        damp = max(damp, Saturate(surface.water * 3.0));
    }

    vec3 sharp = vec3(0.0);
    vec3 smeared = vec3(0.0);
    if(in_mirror > 0.0)
    {
        // One pixel of the reflection further down: right where a wall meets the ground, its own pixel still has some of
        // the inside of the wall (a dotted line along it).
        vec2 uv = pixel * one_over_window;
        uv.y += one_over_view_height / reflection_pixels;
        sharp = textureLod(Reflection, uv, 0.8).rgb; // a little blurry: it has no anti aliasing

        float blur_level = max(log2(DAMP_BLUR * reflection_pixels), 0.0);
        for(int idx = 0; idx < DAMP_SAMPLES; ++idx)
        {
            float along = (float(idx) + 0.5) / float(DAMP_SAMPLES) - 0.5;
            smeared += textureLod(Reflection, uv + vec2(0.0, along * DAMP_SMEAR * one_over_view_height), blur_level).rgb;
        }
        smeared /= float(DAMP_SAMPLES);
    }

    vec3 damp_ground = dry * (1.0 - DAMP_DARKENING * damp) + smeared * (DAMP_REFLECTION * damp);
    vec3 water = dry * (1.0 - PUDDLE_DARKENING) + sharp * PUDDLE_REFLECTION;
    return mix(damp_ground, water, puddle);
}

// What a light gives to a point with this normal. 1 at the light, smoothly 0 at its radius (LightFalloff in light.cpp);
// facing it all of it, edge on or from behind nothing.
float LightAmount(light_t light, vec3 world_pos, vec3 normal)
{
    vec3  to_light = light.position - world_pos;
    float distance_squared = dot(to_light, to_light);
    float falloff = Saturate(1.0 - distance_squared / (light.radius * light.radius));
    float facing = Saturate(dot(normal, to_light) / sqrt(max(distance_squared, 0.000001)));
    return falloff * falloff * facing;
}

// How much of a light gets to this pixel: the average of 9 points around it. They are on the surface itself, so a surface
// does not shadow itself however it is tilted.
float LightVisibility(uint shadow, vec3 world_pos, vec3 normal)
{
    vec3 side = normalize(cross(normal, (abs(normal.y) < 0.9) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    vec3 other = cross(normal, side);
    vec3 middle = world_pos + normal * 0.03; // off the surface
    float visible = 0.0;
    for(int y = -1; y <= 1; ++y)
    {
        for(int x = -1; x <= 1; ++x)
        {
            vec3 where = middle + (side * float(x) + other * float(y)) * SHADOW_SOFTNESS;
            visible += ShadowVisibility(shadow, lights[shadow].position, lights[shadow].radius, where, 0.02);
        }
    }
    return visible / 9.0;
}

void main()
{
    if(useDebugColor != 0)
    {
        out_color = debugColor;
        return;
    }

    // Where the surface faces, from where its neighbour pixels are in the world: the meshes have no normals. It is the
    // triangle's, so a curved model shows its flat faces. What is seen always faces the camera.
    vec3 normal = normalize(cross(dFdx(in_world_pos), dFdy(in_world_pos)));
    if(dot(normal, camera_forward) > 0.0)
    {
        normal = -normal;
    }

    vec3 light = ambient;
    // Two loops: the shadows inside the loop of every light made the whole frame 8 times slower in the GPU, even in a level
    // without any (measured with D3D11: 0.2 -> 1.7 ms).
    for(uint shadow = 0u; shadow < shadow_count; ++shadow)
    {
        float amount = LightAmount(lights[shadow], in_world_pos, normal);
        if(amount > 0.0)
        {
            light += lights[shadow].color * (amount * LightVisibility(shadow, in_world_pos, normal));
        }
    }
    for(uint idx = shadow_count; idx < light_count; ++idx)
    {
        light += lights[idx].color * LightAmount(lights[idx], in_world_pos, normal);
    }

    vec4 texel = texture(Texture0, in_uv);
    surface_t surface;
    surface.color = texel.rgb;
    surface.emissive = emissive * texel.a;
    surface.water = 0.0;
    surface.water_where = vec2(0.0);
    if(addon_count > 0u)
    {
        ApplyAddons(surface, addon_count, in_world_pos, normal);
    }

    vec3 color = surface.color * (light + surface.emissive);
    if((wetness > 0.0) || (surface.water > 0.0))
    {
        color = WetSurface(color, surface, gl_FragCoord.xy, in_world_pos, normal);
    }
    out_color = vec4(color, 1.0);
}
