#include <hatsune/hatsune.slang>

struct Params
{
    float2* positions;
    hatsune::BufferId density;
    uint* pixels;
    uint2 size;
    uint count;
    uint step;
};
[[vk::push_constant]] ConstantBuffer<Params> params;

// Four streams orbit a common center. Only the first replay seeds particles.
float2 seed(uint id)
{
    float radius = 0.045 + 0.92 * float(id) / params.count;
    float jitter = frac(sin(id * 1.231) * 157.37) - 0.5;
    float angle = (id % 4) * 1.5707963 - 3.8 * radius + jitter * (0.25 + 0.8 * radius);
    return radius * float2(cos(angle), sin(angle));
}

[shader("compute")]
[numthreads(128, 1, 1)]
void advance(uint id : SV_DispatchThreadID)
{
    if (id >= params.count) return;
    float2 p;
    if (params.step == 0) p = seed(id);
    else p = params.positions[id];
    float angle = 0.012 / (0.12 + length(p));
    float s = sin(angle), c = cos(angle);
    // Deposit a short trail into a fresh histogram every step.
    for (uint i = 0; i < 8; ++i)
    {
        p = float2(c * p.x - s * p.y, s * p.x + c * p.y);
        float2 screen = float2(1.48 * p.x, 0.76 * p.y - 0.27 * p.x);
        int2 xy = int2(0.5 * (params.size + screen * params.size.y));
        if (all(xy >= 0) && all(xy < int2(params.size)))
        {
            uint ignored;
            RWByteAddressBuffer::get(params.density).InterlockedAdd(4 * (xy.y * params.size.x + xy.x), 1, ignored);
        }
    }
    params.positions[id] = p;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void resolve(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= params.size)) return;
    uint index = id.y * params.size.x + id.x;
    float density = ByteAddressBuffer::get(params.density).Load(4 * index);
    float2 uv = (float2(id.xy) - 0.5 * params.size) / params.size.y;
    float r = length(float2(uv.x / 1.48, (uv.y + 0.27 * uv.x / 1.48) / 0.76));
    float3 tint = lerp(float3(1, 0.37, 0.11), float3(0.08, 0.53, 1.0), smoothstep(0.05, 0.34, r));
    float3 glow = float3(0.95, 0.45, 0.17) * exp(-23 * r) + float3(0.02, 0.025, 0.085);
    uint3 rgb = uint3(round(255 * saturate(glow + 1 - exp(-0.4 * density * tint))));
    params.pixels[index] = rgb.x | (rgb.y << 8) | (rgb.z << 16) | 0xff000000;
}
