// The grid of the floor (y = 0), anti aliased, with the depth of the ground so the meshes hide it. The twin of grid_ps.hlsl.

#include "common.metali"

struct grid_buffer_t // constant_buffer_grid
{
    float4x4 inv_vp;
    float4x4 vp;
    float4   cam_pos;
    float4   cam_target;
};

struct grid_pixel_in_t
{
    float4 pos [[position]];
    float2 ndc [[user(ndc)]];
};

struct grid_pixel_out_t
{
    float4 color [[color(0)]];
    float  depth [[depth(any)]];
};

fragment grid_pixel_out_t grid_ps(grid_pixel_in_t input [[stage_in]], constant grid_buffer_t &b [[buffer(0)]])
{
    grid_pixel_out_t o;

    // Unproject NDC -> world space (near and far points)
    float4 near_h = b.inv_vp * float4(input.ndc, 0.0f, 1.0f);
    float4 far_h  = b.inv_vp * float4(input.ndc, 1.0f, 1.0f);
    float3 near_w = near_h.xyz / near_h.w;
    float3 far_w  = far_h.xyz  / far_h.w;

    // Ray from near to far
    float3 dir = far_w - near_w;

    // Intersect Y=0 plane: near_w.y + t * dir.y = 0
    float t = -near_w.y / dir.y;

    // Discard rays that don't hit the plane in front of the camera
    if(t - 0.0001f < 0.0f)
    {
        discard_fragment();
    }

    float3 hit = near_w + t * dir;

    // Anti-aliased floor tiles using screen-space derivatives.
    float2 coord = hit.xz;
    float2 deriv = fwidth(coord);

    float2 tile_coord = coord * 0.5f;
    float2 tile_deriv = fwidth(tile_coord);
    float2 tile_grid = abs(fract(tile_coord - 0.5f) - 0.5f) / tile_deriv;
    float  tile_line = 1.0f - min(min(tile_grid.x, tile_grid.y), 1.0f);

    float2 block_coord = coord * 0.125f;
    float2 block_deriv = fwidth(block_coord);
    float2 block_grid = abs(fract(block_coord - 0.5f) - 0.5f) / block_deriv;
    float  block_line = 1.0f - min(min(block_grid.x, block_grid.y), 1.0f);

    // Distance fade
    float dist = length(hit.xz - b.cam_target.xz);
    float fade = 1.0f - saturate(dist / 95.0f);
    fade = mix(0.70f, 1.0f, fade);

    float checker = fract(floor(coord.x * 0.5f) + floor(coord.y * 0.5f)) * 0.008f;

    float3 base_color = float3(0.22f, 0.22f, 0.22f) + checker;
    float small_line = tile_line * 0.62f;
    float large_line = block_line * 0.74f;
    float line_alpha = max(small_line, large_line);

    float3 color = base_color;
    color = mix(color, float3(0.006f, 0.006f, 0.006f), small_line);
    color = mix(color, float3(0.002f, 0.002f, 0.002f), large_line);
    float final_alpha = saturate(0.82f * fade + line_alpha * fade);

    // Axis lines
    float axis_x = 1.0f - min(abs(hit.z) / (deriv.y * 2.0f), 1.0f);
    float axis_z = 1.0f - min(abs(hit.x) / (deriv.x * 2.0f), 1.0f);
    if(axis_x > 0.0f)
    {
        color = mix(color, float3(0.9f, 0.15f, 0.15f), axis_x);
        final_alpha = max(final_alpha, axis_x * fade);
    }
    if(axis_z > 0.0f)
    {
        color = mix(color, float3(0.15f, 0.4f, 0.9f), axis_z);
        final_alpha = max(final_alpha, axis_z * fade);
    }

    if(final_alpha - 0.01f < 0.0f)
    {
        discard_fragment();
    }

    // Write correct depth so the grid is occluded by geometry
    float4 clip_pos = b.vp * float4(hit, 1.0f);
    o.depth = clip_pos.z / clip_pos.w;

    o.color = float4(color, final_alpha);
    return o;
}
