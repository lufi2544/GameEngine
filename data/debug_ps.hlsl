// Debug shapes: flat colour, alpha blended (a < 1 lets the scene show through).

struct PS_IN
{
    float4 pos   : SV_POSITION;
    float4 color : COLOR;
};

float4 main(PS_IN input) : SV_TARGET
{
    return input.color;
}
