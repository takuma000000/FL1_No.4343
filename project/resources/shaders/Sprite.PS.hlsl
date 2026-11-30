#include "Sprite.hlsli"

Texture2D<float4> gTexture : register(t0);
SamplerState gSampler : register(s0);

struct Material
{
    float4 color;
    float4 glowColor;
    float4 glowParam; // x=intensity, y=width, z=threshold, w=softness

    int glowEnabled;
    int coverageMask;
    float coverage;
    float coverageAspect;

    float4x4 uvTransform;
};

ConstantBuffer<Material> gMaterial : register(b0);

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
};

PixelShaderOutput main(VertexShaderOutput input)
{
    PixelShaderOutput output;

    // 遷移用スプライトの形状はテクスチャの色やアルファに依存しない。
    if (gMaterial.coverageMask != 0)
    {
        float coverage = gMaterial.coverage;
        float alpha = gMaterial.color.a;
        if (coverage < 1.0f)
        {
            if (gMaterial.coverageMask == 2) // Diagonal
            {
                float diagonal = dot(input.texcoord, float2(0.7f, 0.3f));
                alpha *= step(diagonal, coverage);
            }
            else if (gMaterial.coverageMask == 3) // Iris
            {
                float2 scale = float2(gMaterial.coverageAspect, 1.0f);
                float distanceFromCenter = length((input.texcoord - 0.5f) * scale);
                float radius = (1.0f - coverage) * length(0.5f * scale);
                alpha *= step(radius, distanceFromCenter);
            }
            else if (gMaterial.coverageMask == 4) // Tiles
            {
                // セルごとに固定のしきい値を作り、四角単位で表示を切り替える。
                float2 grid = float2(gMaterial.coverageAspect, 1.0f) * 18.0f;
                uint2 tile = (uint2) floor(input.texcoord * grid);
                uint index = tile.y * (uint) ceil(grid.x) + tile.x;
                uint hash = index * 747796405u + 2891336453u;
                hash = ((hash >> ((hash >> 28u) + 4u)) ^ hash) * 277803737u;
                hash = (hash >> 22u) ^ hash;
                float threshold = (float) (hash >> 9u) / 8388608.0f;
                alpha *= step(threshold, coverage);
            }
        }
        output.color = float4(gMaterial.color.rgb, alpha);
        return output;
    }

    float4 transformedUV = mul(float4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    float2 uv = transformedUV.xy;

    float4 textureColor = gTexture.Sample(gSampler, uv);
    float4 baseColor = gMaterial.color * textureColor;

    float4 finalColor = baseColor;

    float glowIntensity = gMaterial.glowParam.x;
    float glowWidth = gMaterial.glowParam.y;
    float glowThreshold = gMaterial.glowParam.z;
    float glowSoftness = gMaterial.glowParam.w;

    if (gMaterial.glowEnabled != 0 && glowIntensity > 0.0001f)
    {
        uint texW, texH;
        gTexture.GetDimensions(texW, texH);

        float2 texel = 1.0f / float2((float) texW, (float) texH);
        float2 glowStep = texel * max(glowWidth, 0.0f);

        float aC = textureColor.a;
        float aL = gTexture.Sample(gSampler, uv + float2(-glowStep.x, 0.0f)).a;
        float aR = gTexture.Sample(gSampler, uv + float2(glowStep.x, 0.0f)).a;
        float aU = gTexture.Sample(gSampler, uv + float2(0.0f, -glowStep.y)).a;
        float aD = gTexture.Sample(gSampler, uv + float2(0.0f, glowStep.y)).a;
        float aUL = gTexture.Sample(gSampler, uv + float2(-glowStep.x, -glowStep.y)).a;
        float aUR = gTexture.Sample(gSampler, uv + float2(glowStep.x, -glowStep.y)).a;
        float aDL = gTexture.Sample(gSampler, uv + float2(-glowStep.x, glowStep.y)).a;
        float aDR = gTexture.Sample(gSampler, uv + float2(glowStep.x, glowStep.y)).a;

        float aroundMax = max(max(max(aL, aR), max(aU, aD)), max(max(aUL, aUR), max(aDL, aDR)));

        // 輪郭外側にだけ乗るグロー
        float edge = saturate(aroundMax - aC);

        // しきい値とにじみ
        edge = saturate((edge - glowThreshold) * glowSoftness);

        float glowAlpha = edge * glowIntensity * gMaterial.glowColor.a;
        float3 glowRgb = gMaterial.glowColor.rgb * glowAlpha;

        //=========================================================
        // 本体自体も発光させる
        //=========================================================
        // テクスチャ本体のアルファを使って、本体全体を光らせる
        float bodyGlow = aC * glowIntensity;
        // 本体発光
        finalColor.rgb += gMaterial.glowColor.rgb * bodyGlow;
        // 輪郭発光
        finalColor.rgb += glowRgb;

        // アルファは元の輪郭を壊しすぎないよう少しだけ補強
        finalColor.a = saturate(max(finalColor.a, baseColor.a + glowAlpha * 0.35f));
    }

    output.color = finalColor;
    return output;
}