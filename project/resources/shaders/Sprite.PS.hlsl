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

// xy: 泡が弾ける位置、z: 出現するタイミング、w: 泡の半径。
static const float4 kPurificationBubbles[12] =
{
    float4(0.24f, 0.31f, 0.02f, 0.069f),
    float4(0.77f, 0.63f, 0.04f, 0.078f),
    float4(0.56f, 0.18f, 0.09f, 0.052f),
    float4(0.39f, 0.78f, 0.13f, 0.077f),
    float4(0.89f, 0.27f, 0.17f, 0.064f),
    float4(0.09f, 0.58f, 0.22f, 0.056f),
    float4(0.62f, 0.49f, 0.27f, 0.085f),
    float4(0.81f, 0.87f, 0.30f, 0.054f),
    float4(0.17f, 0.83f, 0.34f, 0.057f),
    float4(0.09f, 0.13f, 0.38f, 0.050f),
    float4(0.53f, 0.89f, 0.41f, 0.061f),
    float4(0.94f, 0.52f, 0.45f, 0.049f)
};

float4 DrawPurification(float2 uv, float2 scale, float coverage, float4 source)
{
    float progress = 1.0f - coverage;
    float cleaned = 0.0f;
    float white = 0.0f;

    [loop]
    for (int i = 0; i < 12; ++i)
    {
        float4 bubble = kPurificationBubbles[i];
        float age = progress - bubble.z;
        if (age <= 0.0f)
        {
            continue;
        }

        const float popTime = 0.18f;
        float2 hitOffset = (uv - bubble.xy) * scale;
        float distanceToHit = length(hitOffset);
        if (age < popTime)
        {
            // 透明な泡が少し浮き、白い縁と反射だけがはっきり見える。
            float rise = saturate(age / popTime);
            float2 offset = hitOffset - float2(0.0f, 0.035f * (1.0f - rise));
            float radius = bubble.w * lerp(0.55f, 1.0f, rise);
            float rim = 1.0f - smoothstep(0.0015f, 0.006f, abs(length(offset) - radius));
            float highlight = 1.0f - smoothstep(0.005f, 0.018f,
                length(offset - radius * float2(-0.36f, -0.42f)));
            white = max(white, max(rim * 0.84f, highlight) * smoothstep(0.0f, 0.05f, age));
        }
        else
        {
            // 弾けた場所から丸く透明になり、隣の浄化範囲とつながる。
            float burst = saturate((age - popTime) / (1.0f - bubble.z - popTime));
            float radius = lerp(0.0f, 0.40f * max(1.0f, scale.x / 1.78f), smoothstep(0.0f, 1.0f, burst));
            cleaned = max(cleaned, smoothstep(0.0f, 0.013f, radius - distanceToHit));
            float rim = 1.0f - smoothstep(0.002f, 0.012f, abs(distanceToHit - radius - 0.008f));
            float flash = (1.0f - smoothstep(0.0f, 0.23f, burst))
                * (1.0f - smoothstep(bubble.w * 0.55f, bubble.w * 1.35f, distanceToHit));
            white = max(white, max(rim * (1.0f - burst) * 0.75f, flash));
        }
    }

    float tail = 1.0f - smoothstep(0.94f, 1.0f, progress);
    float infectionAlpha = source.a * (1.0f - cleaned) * tail;
    white *= tail * source.a;
    float alpha = white + infectionAlpha * (1.0f - white);
    float3 rgb = (float3(1.0f, 1.0f, 1.0f) * white
        + source.rgb * infectionAlpha * (1.0f - white)) / max(alpha, 0.00001f);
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
    if (gMaterial.coverageMask != 0 && gMaterial.coverageMask != 8)
    {
        float coverage = gMaterial.coverage;
        float alpha = gMaterial.color.a;
        if (coverage < 1.0f)
        {
            float2 scale = float2(gMaterial.coverageAspect, 1.0f);
            if (gMaterial.coverageMask == 5) // Purification
            {
                output.color = DrawPurification(input.texcoord, scale, coverage, float4(gMaterial.color.rgb, 1.0f));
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

    if (gMaterial.coverageMask == 8 && gMaterial.coverage < 1.0f) // TexturedPurification
    {
        // 別々のスプライトにも同じ画面座標を使い、文字と絵を一枚のように浄化する。
        output.color = DrawPurification(input.screenUV, float2(gMaterial.coverageAspect, 1.0f),
            gMaterial.coverage, baseColor);
        return output;
    }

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