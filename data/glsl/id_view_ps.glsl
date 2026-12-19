// The twin of ../id_view_ps.hlsl.
//
// ID view (F2 / --view ids): the ID buffer shown with a flat colour per entity, to see what the renderer thinks each
// pixel belongs to. 0 (nothing) is black. The colour comes from a hash of the id: always the same for the same id,
// and neighbour ids (3, 4) get very different colours.

layout(binding = 0) uniform usampler2D IdTexture;

layout(location = 0) out vec4 out_color;

void main()
{
    uint id = texelFetch(IdTexture, ivec2(gl_FragCoord.xy), 0).r;
    if(id == 0u)
    {
        out_color = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // Integer hash (Knuth's multiplicative + a xorshift) -> 3 bytes, kept away from black.
    uint h = id * 2654435761u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    vec3 c = vec3(h & 255u, (h >> 8) & 255u, (h >> 16) & 255u) / 255.0;
    out_color = vec4(0.15 + 0.85 * c, 1.0);
}
