#include <hatsune/hatsune.slang>

struct PostParams
{
    hatsune::ImageViewId hdr;
    hatsune::ImageViewId ldr;
    uint2 size;
    float exposure;
};
[[vk::push_constant]] ConstantBuffer<PostParams> params;

[shader("compute")]
[numthreads(8, 8, 1)]
void tonemap(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= params.size)) return;
    Texture2D<float4> source = Texture2D<float4>::get(params.hdr);
    float3 color = source.Load(int3(id.xy, 0)).rgb;
    // A small cross-shaped highlight filter around emissive surfaces.
    float3 glow = 0;
    int2 directions[] = {int2(1, 0), int2(0, 1), int2(-1, 0), int2(0, -1)};
    for (int tap = 0; tap < 3; ++tap)
    {
        for (int k = 0; k < 4; ++k)
        {
            int2 p = int2(id.xy) + directions[k] * (1 << tap);
            p = clamp(p, int2(0), int2(params.size) - 1);
            float3 sampleColor = source.Load(int3(p, 0)).rgb;
            glow += max(sampleColor - 1.2, 0) / (tap + 1);
        }
    }
    color += glow * 0.038;
    float2 uv = (float2(id.xy) + 0.5) / float2(params.size) - 0.5;
    float3 x = color * params.exposure * (1 - 0.85 * dot(uv, uv));
    float3 mapped = saturate(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14));
    // Store display-encoded pixels so headless readback needs no conversion.
    float3 srgb = select(mapped <= 0.0031308, 12.92 * mapped, 1.055 * pow(mapped, 1.0 / 2.4) - 0.055);
    RWTexture2D<float4>::get(params.ldr)[id.xy] = float4(srgb, 1);
}
