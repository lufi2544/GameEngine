// The twin of ../debug_ps.hlsl. Debug shapes: flat colour, alpha blended (a < 1 lets the scene show through).

layout(location = 0) in vec4 in_color;
layout(location = 0) out vec4 out_color;

void main()
{
    out_color = in_color;
}
