// ID buffer for debug shapes: the pick id of each shape (gizmo arrows...). Shapes with pick id 0 are not pickable:
// discarded, so they do not hide what is under them. The twin of debug_id_ps.hlsl.

#include "common.metali"

fragment uint debug_id_ps(debug_vertex_out_t input [[stage_in]])
{
    if(input.pick_id == 0)
    {
        discard_fragment();
    }
    return input.pick_id;
}
