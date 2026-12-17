// ID buffer for sprites: the same alpha cut as sprite_ps.hlsl, so a click on the transparent part of a sprite picks
// whatever is behind it, not the sprite.

Texture2D    SpriteTexture : register(t0);
SamplerState SpriteSampler : register(s0);

cbuffer IdBuffer : register(b2)
{
    uint entity_id;
};

struct PS_IN
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

uint main(PS_IN input) : SV_TARGET
{
    float4 color = SpriteTexture.Sample(SpriteSampler, input.uv);
    clip(color.a - 0.5f);
    return entity_id;
}
