#include <hatsune/hatsune.slang>

struct CompositeParams
{
    hatsune::ImageViewId ldr;
    uint srgbAttachment;
};
[[vk::push_constant]] ConstantBuffer<CompositeParams> params;

[shader("vertex")]
float4 fullscreen(uint id : SV_VertexID) : SV_Position
{
    return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}

[shader("fragment")]
float4 composite(float4 position : SV_Position) : SV_Target
{
    float3 c = Texture2D<float4>::get(params.ldr).Load(int3(int2(position.xy), 0)).rgb;
    if (params.srgbAttachment != 0)
        c = select(c <= 0.04045, c / 12.92, pow((c + 0.055) / 1.055, 2.4));
    return float4(c, 1);
}
