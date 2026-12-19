// Debug shapes: flat colour, alpha blended (a < 1 lets the scene show through). The twin of debug_ps.hlsl.

#include "common.metali"

fragment float4 debug_ps(debug_vertex_out_t input [[stage_in]])
{
    return input.color;
}
