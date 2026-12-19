// The twin of ../grid_ps.hlsl. The ground grid, worked out for each pixel: where its ray meets y = 0.

layout(std140, binding = 10) uniform GridBuffer
{
    mat4  inv_vp;
    mat4  vp;
    vec3  cam_pos;
    float pad0;
    vec3  cam_target;
    float pad1;
};

layout(location = 0) in vec2 in_ndc;
layout(location = 0) out vec4 out_color;

void main()
{
    // Unproject NDC -> world space (near and far points)
    vec4 near_h = inv_vp * vec4(in_ndc, 0.0, 1.0);
    vec4 far_h  = inv_vp * vec4(in_ndc, 1.0, 1.0);
    vec3 near_w = near_h.xyz / near_h.w;
    vec3 far_w  = far_h.xyz  / far_h.w;

    // Ray from near to far
    vec3 dir = far_w - near_w;

    // Intersect Y=0 plane: near_w.y + t * dir.y = 0
    float t = -near_w.y / dir.y;

    vec3 hit = near_w + t * dir;

    // Anti-aliased floor tiles using screen-space derivatives. Before any discard: after one they are not defined.
    vec2 coord = hit.xz;
    vec2 deriv = fwidth(coord);

    vec2  tile_coord = coord * 0.5;
    vec2  tile_deriv = fwidth(tile_coord);
    vec2  tile_grid = abs(fract(tile_coord - 0.5) - 0.5) / tile_deriv;
    float tile_line = 1.0 - min(min(tile_grid.x, tile_grid.y), 1.0);

    vec2  block_coord = coord * 0.125;
    vec2  block_deriv = fwidth(block_coord);
    vec2  block_grid = abs(fract(block_coord - 0.5) - 0.5) / block_deriv;
    float block_line = 1.0 - min(min(block_grid.x, block_grid.y), 1.0);

    // Discard rays that don't hit the plane in front of the camera
    if(t - 0.0001 < 0.0)
    {
        discard;
    }

    // Distance fade
    float dist = length(hit.xz - cam_target.xz);
    float fade = 1.0 - clamp(dist / 95.0, 0.0, 1.0);
    fade = mix(0.70, 1.0, fade);

    float checker = fract(floor(coord.x * 0.5) + floor(coord.y * 0.5)) * 0.008;

    vec3 base_color = vec3(0.22) + checker;
    float small_line = tile_line * 0.62;
    float large_line = block_line * 0.74;
    float line_alpha = max(small_line, large_line);

    vec3 color = base_color;
    color = mix(color, vec3(0.006), small_line);
    color = mix(color, vec3(0.002), large_line);
    float final_alpha = clamp(0.82 * fade + line_alpha * fade, 0.0, 1.0);

    // Axis lines
    float axis_x = 1.0 - min(abs(hit.z) / (deriv.y * 2.0), 1.0);
    float axis_z = 1.0 - min(abs(hit.x) / (deriv.x * 2.0), 1.0);
    if(axis_x > 0.0)
    {
        color = mix(color, vec3(0.9, 0.15, 0.15), axis_x);
        final_alpha = max(final_alpha, axis_x * fade);
    }
    if(axis_z > 0.0)
    {
        color = mix(color, vec3(0.15, 0.4, 0.9), axis_z);
        final_alpha = max(final_alpha, axis_z * fade);
    }

    if(final_alpha - 0.01 < 0.0)
    {
        discard;
    }

    // Write correct depth so the grid is occluded by geometry
    vec4 clip_pos = vp * vec4(hit, 1.0);
    gl_FragDepth = clip_pos.z / clip_pos.w;

    out_color = vec4(color, final_alpha);
}
