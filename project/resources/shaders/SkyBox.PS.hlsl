#include "SkyBox.hlsli"

TextureCube<float4> gTexture : register(t0);
SamplerState gSampler : register(s0);

struct Material
{
    float4 color;
    float flowPhase;
    float flowEnabled;
    float neuralPhase;
    float neuralEnabled;
    float3 cameraPosition;
    float padding;
};

ConstantBuffer<Material> gMaterial : register(b0);

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
};

// Keep the angular grid continuous across the back of each cylindrical layer.
float2 NeuralNode(float2 cell, float columns)
{
    float2 wrapped = float2(cell.x - columns * floor(cell.x / columns), cell.y);
    float2 random = frac(sin(float2(dot(wrapped, float2(37.1f, 19.7f)),
                                    dot(wrapped, float2(13.5f, 57.2f)))) * 43758.5453f);
    return cell + 0.5f + (random - 0.5f) * 0.53f;
}

float NeuralBranch(float2 uv, float2 start, float2 end, float width, float aa)
{
    float2 segment = end - start;
    float t = saturate(dot(uv - start, segment) / dot(segment, segment));
    return 1.0f - smoothstep(width, width + aa, length(uv - start - t * segment));
}

float3 NeuralLayer(float3 background, float3 ray, float radius, float columns, float opacity)
{
    // Intersect the camera ray with a world-space layer around the stage.
    float2 origin = gMaterial.cameraPosition.xy;
    float a = max(dot(ray.xy, ray.xy), 0.000001f);
    float b = dot(origin, ray.xy);
    float discriminant = b * b - a * (dot(origin, origin) - radius * radius);
    float rayDistance = (-b + sqrt(max(discriminant, 0.0f))) / a;
    float3 hit = gMaterial.cameraPosition + ray * max(rayDistance, 0.0f);
    float2 uv = float2((atan2(hit.y, hit.x) / 6.2831853f + 0.5f) * columns,
                       hit.z / 43.0f + radius * 0.017f);
    float dx = ddx(uv.x);
    float dy = ddy(uv.x);
    dx -= columns * round(dx / columns);
    dy -= columns * round(dy / columns);
    float aa = clamp(max(abs(dx) + abs(dy), fwidth(uv.y)), 0.006f, 0.055f);
    if (discriminant <= 0.0f || rayDistance <= 0.0f || rayDistance >= 325.0f)
    {
        return background;
    }

    float fibers = 0.0f;
    float bodies = 0.0f;
    float signal = 0.0f;
    float2 baseCell = floor(uv);
    [unroll] for (int y = -1; y <= 1; ++y)
    {
        [unroll] for (int x = -1; x <= 1; ++x)
        {
            float2 cell = baseCell + float2(x, y);
            float2 node = NeuralNode(cell, columns);
            float bodyDistance = length((uv - node) * float2(1.0f, 1.4f));
            bodies = max(bodies, 1.0f - smoothstep(0.069f, 0.11f + aa, bodyDistance));
            signal = max(signal, 0.30f * (1.0f - smoothstep(0.026f, 0.045f + aa, bodyDistance)));
            [unroll] for (int axis = 0; axis < 2; ++axis)
            {
                float2 next = NeuralNode(cell + (axis == 0 ? float2(1, 0) : float2(0, 1)), columns);
                float2 segment = next - node;
                float2 side = float2(-segment.y, segment.x);
                float2 bend = node + segment * 0.47f + side * 0.13f;
                float trunk = max(NeuralBranch(uv, node, bend, 0.013f, aa),
                                  NeuralBranch(uv, bend, next, 0.010f, aa));
                float2 fork = node + segment * 0.24f - side * 0.18f;
                float branch = max(NeuralBranch(uv, node, fork, 0.008f, aa),
                                   NeuralBranch(uv, fork, fork + 0.12f * segment - 0.11f * side, 0.004f, aa));
                fibers = max(fibers, max(trunk, branch * 0.67f));
                float t = saturate(dot(uv - node, segment) / dot(segment, segment));
                float pulse = pow(saturate(0.5f + 0.5f * cos(6.2831853f * t - gMaterial.neuralPhase
                                  + 6.2831853f * (node.x - cell.x) + axis * 1.7f)), 14.0f);
                signal = max(signal, pulse * trunk);
            }
        }
    }
    float fade = opacity * (1.0f - smoothstep(165.0f, 325.0f, rayDistance));
    float3 violet = float3(0.15f, 0.025f, 0.65f);
    float3 lavender = float3(0.48f, 0.22f, 1.0f);
    background = lerp(background, lerp(violet, lavender, bodies), fade * max(fibers * 0.88f, bodies));
    return lerp(background, float3(0.62f, 0.53f, 1.0f), fade * signal * 0.85f);
}

PixelShaderOutput main(VertexShaderOutput input)
{
   PixelShaderOutput output;
    float4 textureColor = gTexture.Sample(gSampler, input.texcoord);
    if (gMaterial.flowEnabled > 0.0f)
   {
       const float3 direction = normalize(input.texcoord);
       const float longitude = atan2(direction.x, direction.z + (abs(direction.y) == 1.0f ? 0.0001f : 0.0f));
       const float phase = 14.0f * (longitude - gMaterial.flowPhase) + 3.0f * direction.y;
       const float pulse = pow(0.5f + 0.5f * cos(phase), 5.0f);
       // The alpha channel marks the inside of the vessels.
       textureColor.rgb = lerp(textureColor.rgb, float3(1.0f, 0.40f, 0.53f), textureColor.a * pulse * 0.72f);
       textureColor.a = 1.0f;
   }
   if (gMaterial.neuralEnabled > 0.0f)
   {
       float3 ray = normalize(input.viewRayWS);
       textureColor.rgb = NeuralLayer(textureColor.rgb, ray, 127.0f, 36.0f, 0.57f);
       textureColor.rgb = NeuralLayer(textureColor.rgb, ray, 72.0f, 22.0f, 0.93f);
   }
   output.color = textureColor * gMaterial.color;
    return output;
}