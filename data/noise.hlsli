// Smooth noise from 0 to 1, always the same in the same place. With whole numbers: a hash made with sin() is different in
// each GPU, and the puddles would be in other places.
float NoiseAt(int2 cell)
{
    uint hash = (uint)cell.x * 374761393u + (uint)cell.y * 668265263u;
    hash = (hash ^ (hash >> 13)) * 1274126177u;
    return (float)((hash ^ (hash >> 16)) & 0xFFFF) / 65535.0f;
}

float Noise(float2 where)
{
    float2 cell = floor(where);
    float2 inside = where - cell;
    float2 blend = inside * inside * (3.0f - 2.0f * inside);
    int2 corner = int2(cell);
    return lerp(lerp(NoiseAt(corner), NoiseAt(corner + int2(1, 0)), blend.x),
                lerp(NoiseAt(corner + int2(0, 1)), NoiseAt(corner + int2(1, 1)), blend.x), blend.y);
}

// Three sizes of it together: big shapes with small details.
float NoiseDetailed(float2 where)
{
    return Noise(where) * 0.6f + Noise(where * 2.3f) * 0.27f + Noise(where * 5.1f) * 0.13f;
}

// Turns "how much" (0..1) into where there is something and where there is not: with 0 nowhere, with 1 everywhere, between
// them in patches, more and bigger. So what fades out breaks up instead, and no edge looks like the brush that painted it.
float NoisePatches(float amount, float2 where, float softness)
{
    float edge = lerp(1.0f, -softness, amount);
    return smoothstep(edge, edge + softness, NoiseDetailed(where));
}
