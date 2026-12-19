struct Params
{
    uint* source;
    float4* blur;
    uint* output;
    uint2 size;
};
[[vk::push_constant]] ConstantBuffer<Params> params;

float3 unpack(uint pixel)
{
    return float3(pixel & 255, (pixel >> 8) & 255, (pixel >> 16) & 255) / 255.0;
}

// A separable tent filter. The 33 weights on each axis sum to 17 * 17.
static const int radius = 16;
float weight(int i)
{
    float halfSpan = radius + 1;
    return (halfSpan - abs(i)) / (halfSpan * halfSpan);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void horizontal(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= params.size)) return;
    float3 sum = 0;
    for (int i = -radius; i <= radius; ++i)
    {
        uint x = clamp(int(id.x) + i, 0, int(params.size.x) - 1);
        float3 c = unpack(params.source[id.y * params.size.x + x]);
        if (max(c.r, max(c.g, c.b)) > 0.8)
            sum += weight(i) * c;
    }
    params.blur[id.y * params.size.x + id.x] = float4(sum, 0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void combine(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= params.size)) return;
    float3 sum = 0;
    for (int i = -radius; i <= radius; ++i)
    {
        uint y = clamp(int(id.y) + i, 0, int(params.size.y) - 1);
        sum += weight(i) * params.blur[y * params.size.x + id.x].rgb;
    }
    uint index = id.y * params.size.x + id.x;
    uint3 rgb = uint3(round(255 * saturate(unpack(params.source[index]) + 2.4 * sum)));
    params.output[index] = rgb.x | (rgb.y << 8) | (rgb.z << 16) | 0xff000000;
}
