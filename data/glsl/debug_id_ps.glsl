// The twin of ../debug_id_ps.hlsl.
//
// ID buffer for debug shapes: the pick id of each shape (gizmo arrows...). Shapes with pick id 0 are not pickable:
// discarded, so they do not hide what is under them.

layout(location = 1) flat in uint in_pick_id;
layout(location = 0) out uint out_id;

void main()
{
    if(in_pick_id == 0u)
    {
        discard;
    }
    out_id = in_pick_id;
}
