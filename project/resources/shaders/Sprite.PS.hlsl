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

float4 DrawPurification(float2 uv, float2 scale, float coverage, float3 color)
{
    float2 centered = (uv - 0.5f) * scale;
    float radius = length(centered) / length(0.5f * scale);
    float ripple = 0.018f * sin(centered.x * 24.0f + coverage * 9.0f)
        * sin(centered.y * 21.0f - coverage * 8.0f);
    float wave = coverage * 1.20f - 0.04f - radius + ripple;
    float envelope = smoothstep(0.0f, 0.06f, coverage)
        * (1.0f - smoothstep(0.78f, 0.97f, coverage));

    // 波頭は白く鋭く、その後ろに透明な水色の残光を引く。
    float crest = 1.0f - smoothstep(0.004f, 0.022f, abs(wave));
    float wake = smoothstep(0.0f, 0.035f, wave)
        * (1.0f - smoothstep(0.045f, 0.18f, wave));
    float shimmer = 0.65f + 0.35f * sin(centered.x * 36.0f + centered.y * 25.0f - coverage * 20.0f);
    float lightAlpha = saturate(0.85f * crest + 0.32f * wake * shimmer) * envelope;
    float3 lightColor = lerp(float3(0.25f, 0.75f, 0.94f), float3(0.94f, 0.99f, 1.0f), crest);

    // 斑点は波が近づくと見え、波が通過すると縮んで透ける。
    float2 spotUV = uv * scale * 18.0f;
    float2 cell = floor(spotUV);
    float variation = frac(sin(dot(cell, float2(12.9898f, 78.233f))) * 43758.5453f);
    float2 offset = float2(variation, frac(variation * 7.31f)) * 0.34f - 0.17f;
    float spotDistance = length(frac(spotUV) - 0.5f - offset);
    float remaining = 1.0f - smoothstep(-0.035f, 0.075f, wave);
    float spotRadius = (0.09f + variation * 0.17f) * remaining;
    float spot = 1.0f - smoothstep(spotRadius * 0.5f, spotRadius + 0.025f, spotDistance);
    float spotAlpha = spot * remaining * smoothstep(-0.43f, -0.12f, wave) * envelope * 0.72f;

    // 光の輪が通った内側から画面を隠し、輪が四隅を抜けたら全面を覆う。
    float coverAlpha = smoothstep(0.0f, 0.025f, wave);
    float effectAlpha = lightAlpha + spotAlpha * (1.0f - lightAlpha);
    float3 effectRgb = lightColor * lightAlpha
        + float3(0.55f, 0.14f, 0.72f) * spotAlpha * (1.0f - lightAlpha);
    float alpha = effectAlpha * (1.0f - coverAlpha) + coverAlpha;
    float3 rgb = (effectRgb * (1.0f - coverAlpha) + color * coverAlpha) / max(alpha, 0.00001f);
    return float4(rgb, alpha);
}

float4 DrawPurificationReveal(float2 uv, float2 scale, float coverage, float3 color)
{
    // 切り替え直後は全面を隠し、輪が中央へ戻るにつれて外側から次の画面を見せる。
    float progress = smoothstep(0.12f, 1.0f, 1.0f - coverage);
    float radius = length((uv - 0.5f) * scale) / length(0.5f * scale);
    float front = radius - (1.04f - 1.08f * progress);
    float hidden = 1.0f - smoothstep(-0.02f, 0.02f, front);
    float glow = (1.0f - smoothstep(0.0f, 0.035f, abs(front)))
        * smoothstep(0.0f, 0.08f, progress)
        * (1.0f - smoothstep(0.88f, 1.0f, progress))
        * 0.75f;
    float alpha = glow + hidden * (1.0f - glow);
    float3 rgb = (float3(0.70f, 0.94f, 1.0f) * glow + color * hidden * (1.0f - glow))
        / max(alpha, 0.00001f);
    return float4(rgb, alpha);
}

float4 DrawInfection(float2 uv, float2 scale, float coverage, float3 color)
{
    // 複数の感染源から斑点が広がり、隣り合う斑点とつながる。
    float distanceFromSeed = length((uv - 0.5f) * scale);
    distanceFromSeed = min(distanceFromSeed, length((uv - float2(0.19f, 0.27f)) * scale));
    distanceFromSeed = min(distanceFromSeed, length((uv - float2(0.76f, 0.23f)) * scale));
    distanceFromSeed = min(distanceFromSeed, length((uv - float2(0.28f, 0.79f)) * scale));
    distanceFromSeed = min(distanceFromSeed, length((uv - float2(0.83f, 0.73f)) * scale));
    float distanceAlongScreen = distanceFromSeed / length(0.5f * scale);
    distanceAlongScreen *= 1.0f + 0.10f * sin(uv.x * 73.0f) * sin(uv.y * 61.0f);
    float spread = coverage * 1.2f - distanceAlongScreen;
    float alpha = smoothstep(-0.014f, 0.014f, spread) * smoothstep(0.0f, 0.04f, coverage);
    float rim = 1.0f - smoothstep(0.0f, 0.035f, abs(spread));
    return float4(lerp(color, float3(0.55f, 0.12f, 0.62f), rim), alpha);
}

float4 DrawCellMembrane(float2 uv, float2 scale, float coverage, float3 color)
{
    float2 centered = (uv - 0.5f) * scale;
    float angle = atan2(centered.y, centered.x + 0.000001f);
    float ripple = 1.0f + 0.065f * sin(angle * 5.0f + coverage * 7.0f)
        + 0.035f * sin(angle * 9.0f - coverage * 5.0f);
    float radius = (1.0f - coverage) * length(0.5f * scale) * 1.15f * ripple;
    float edgeDistance = (length(centered) - radius) / length(0.5f * scale);
    float alpha = smoothstep(-0.012f, 0.012f, edgeDistance);
    alpha = lerp(alpha * smoothstep(0.0f, 0.06f, coverage), 1.0f, smoothstep(0.95f, 1.0f, coverage));
    float membrane = (1.0f - smoothstep(0.0f, 0.045f, abs(edgeDistance)))
        * (1.0f - smoothstep(0.86f, 1.0f, coverage));
    return float4(lerp(color, float3(0.26f, 0.78f, 0.59f), membrane), alpha);
}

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
            float2 scale = float2(gMaterial.coverageAspect, 1.0f);
            if (gMaterial.coverageMask == 5) // Purification
            {
                output.color = DrawPurification(input.texcoord, scale, coverage, gMaterial.color.rgb);
                return output;
            }
            if (gMaterial.coverageMask == 8) // PurificationReveal
            {
                output.color = DrawPurificationReveal(input.texcoord, scale, coverage, gMaterial.color.rgb);
                return output;
            }
            if (gMaterial.coverageMask == 6) // Infection
            {
                output.color = DrawInfection(input.texcoord, scale, coverage, gMaterial.color.rgb);
                return output;
            }
            if (gMaterial.coverageMask == 7) // CellMembrane
            {
                output.color = DrawCellMembrane(input.texcoord, scale, coverage, gMaterial.color.rgb);
                return output;
            }
            if (gMaterial.coverageMask == 2) // Diagonal
            {
                float diagonal = dot(input.texcoord, float2(0.7f, 0.3f));
                alpha *= step(diagonal, coverage);
            }
            else if (gMaterial.coverageMask == 3) // Iris
            {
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