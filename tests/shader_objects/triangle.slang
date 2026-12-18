#include <hatsune/hatsune.slang>

struct Params
{
    hatsune::ImageViewId color;
    hatsune::SamplerId filter;
    hatsune::ImageViewId storage;
    hatsune::BufferId result;
    uint marker;
    uint bias;
};

[[vk::push_constant]] ConstantBuffer<Params> params;

[shader("vertex")]
float4 vertex(uint id : SV_VertexID) : SV_Position
{
    // One oversized triangle covers the whole attachment without a vertex buffer.
    return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}

[shader("fragment")]
float4 fragment() : SV_Target
{
    return float4(float(params.marker) / 255.0, 0, 0, 1);
}

[shader("compute")]
[numthreads(1, 1, 1)]
void sampleColor()
{
    float4 color = Texture2D<float4>::get(params.color).SampleLevel(params.filter.get(), float2(0.5), 0);
    uint value = uint(round(color.r * 255.0));
    RWTexture2D<uint>::get_formatted(params.storage)[uint2(0, 0)] = value + params.bias;
    uint* result = (uint*)params.result.device_address();
    result[0] = value;
}
