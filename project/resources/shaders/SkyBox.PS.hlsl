#include "SkyBox.hlsli"

TextureCube<float4> gTexture : register(t0);
SamplerState gSampler : register(s0);

struct Material
{
    float4 color;
    float flowPhase;
    float flowEnabled;
    float2 padding;
};

ConstantBuffer<Material> gMaterial : register(b0);

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
};

PixelShaderOutput main(VertexShaderOutput input)
{
   PixelShaderOutput output;
    float4 textureColor = gTexture.Sample(gSampler, input.texcoord);
    if (gMaterial.flowEnabled > 0.0f)
   {
       const float3 direction = normalize(input.texcoord);
       const float longitude = atan2(direction.x, direction.z + (abs(direction.y) == 1.0f ? 0.0001f : 0.0f));
       const float phase = 14.0f * (longitude - gMaterial.flowPhase) + 3.0f * direction.y;
       const float pulse = pow(0.5f + 0.5f * cos(phase), 10.0f);
       // The alpha channel marks the inside of the vessels.
       textureColor.rgb = lerp(textureColor.rgb, float3(1.0f, 0.82f, 0.90f), textureColor.a * pulse * 0.64f);
       textureColor.a = 1.0f;
   }
   output.color = textureColor * gMaterial.color;
    return output;
}