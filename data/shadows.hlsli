// What the lights with shadows see (RenderShadowMaps in renderer_windows.cpp): for each one a cube of 6 images around it with
// how far the first thing is in every direction. A point further than that is in the shadow of that thing.

#define SHADOW_NEAR_SHARE 0.01f // LIGHT_SHADOW_NEAR_SHARE in light.h

TextureCubeArray<float> ShadowMaps    : register(t3);
SamplerComparisonState  ShadowSampler : register(s3); // compares with 4 texels and gives the average: soft between them

// 1 = the light gets to this point, 0 = something is in front. bias: world units, how much nearer to the light the point is
// taken to be (the images have a limited resolution: without it surfaces would shadow themselves).
float ShadowVisibility(int shadow, float3 light_position, float radius, float3 where, float bias)
{
    float3 from_light = where - light_position;
    float3 along = abs(from_light);

    // The depth that face of the cube stored: from its own forward axis, the biggest of the three. The projection is the one
    // of RenderShadowMaps: near = radius * SHADOW_NEAR_SHARE, far = radius.
    float distance = max(max(along.x, max(along.y, along.z)) - bias, radius * SHADOW_NEAR_SHARE);
    float depth = (1.0f - radius * SHADOW_NEAR_SHARE / distance) / (1.0f - SHADOW_NEAR_SHARE);
    return ShadowMaps.SampleCmpLevelZero(ShadowSampler, float4(from_light, (float)shadow), depth);
}
