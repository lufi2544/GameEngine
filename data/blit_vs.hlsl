// Fullscreen triangle without vertex buffer: the 3 vertices are made from SV_VertexID.
// One big triangle that covers the viewport (and gets clipped) is cheaper than a quad of 2 triangles
// and has no diagonal seam. The viewport set on the CPU decides where on the window it lands (letterbox).

struct VS_OUT
{
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VS_OUT main(uint id : SV_VertexID)
{
    // id 0 -> (0,0), 1 -> (2,0), 2 -> (0,2) in uv space.
    float2 uv = float2((id << 1) & 2, id & 2);

    VS_OUT o;
    o.uv  = uv;
    o.pos = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    return o;
}
