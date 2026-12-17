// ID buffer for debug shapes: the pick id of each shape (gizmo arrows...). Shapes with pick id 0 are not pickable:
// discarded, so they do not hide what is under them.

struct PS_IN
{
    float4 pos     : SV_POSITION;
    float4 color   : COLOR;
    nointerpolation uint pick_id : PICK_ID;
};

uint main(PS_IN input) : SV_TARGET
{
    if(input.pick_id == 0)
    {
        discard;
    }
    return input.pick_id;
}
