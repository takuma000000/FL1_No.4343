#include "SkyBox.hlsli"

cbuffer Transform : register(b0)
{
    matrix viewProjection;
    matrix world;
};

struct VSInput
{
    float3 position : POSITION;
};

VertexShaderOutput main(VSInput input)
{
    VertexShaderOutput output;
    float4 pos = mul(float4(input.position, 1), world);
    output.position = mul(pos, viewProjection).xyww; // ここ!!
    output.texcoord = input.position;
    output.viewRayWS = pos.xyz;
    return output;
}
