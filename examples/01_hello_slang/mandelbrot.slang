struct Params
{
    uint* pixels;
    uint2 size;
};
[[vk::push_constant]] ConstantBuffer<Params> params;

[shader("compute")]
[numthreads(8, 8, 1)]
void paint(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= params.size)) return;
    float2 c = float2(-0.65, 0) + (float2(id.xy) + 0.5 - 0.5 * params.size) * (2.35 / params.size.y);
    float2 z = 0;
    float3 color = float3(0.018, 0.025, 0.08);
    for (uint i = 0; i < 160; ++i)
    {
        z = float2(z.x * z.x - z.y * z.y, 2 * z.x * z.y) + c;
        if (dot(z, z) > 256)
        {
            float t = i + 1 - log2(log2(length(z)));
            color = 0.52 + 0.46 * cos(0.47 * t + float3(3.2, 4.65, 5.3));
            break;
        }
    }
    uint3 rgb = uint3(round(color * 255));
    params.pixels[id.y * params.size.x + id.x] = rgb.x | (rgb.y << 8) | (rgb.z << 16) | 0xff000000;
}
