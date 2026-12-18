// A mesh: its texture times the light that reaches each pixel (the ambient of the level + every light in reach), plus
// the light it gives off by itself (emissive, where the texture's alpha says so: the tube of a sign, not its frame).
// The result can be brighter than white: the scene image is HDR and what is over white glows (bloom_ps.hlsl).

#define MAX_LIGHTS 64 // light.h

struct light_t
{
    float3 position; // world
    float  radius;
    float3 color;    // linear, with the intensity in it
    float  padding;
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
    float   light_padding;
    light_t lights[MAX_LIGHTS];
};

Texture2D Texture0 : register(t0);
SamplerState Sampler0 : register(s0);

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
    for(uint idx = 0; idx < light_count; ++idx)
    {
        float3 to_light = lights[idx].position - input.world_pos;
        float  distance_squared = dot(to_light, to_light);

        // 1 at the light, smoothly 0 at its radius (LightFalloff in light.cpp).
        float falloff = saturate(1.0f - distance_squared / (lights[idx].radius * lights[idx].radius));
        if(falloff > 0.0f)
        {
            // Facing it: all of it. Edge on or from behind: nothing.
            float facing = saturate(dot(normal, to_light) / sqrt(max(distance_squared, 0.000001f)));
            light += lights[idx].color * (falloff * falloff * facing);
        }
    }

    float4 surface = Texture0.Sample(Sampler0, input.uv);
    return float4(surface.rgb * (light + emissive * surface.a), 1.0f);
}
