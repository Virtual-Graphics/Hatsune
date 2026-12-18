#include <hatsune/hatsune.slang>

struct FillData
{
    uint count;
    uint* output;
    float3 weights;
    int offsets[2];
};

[[vk::push_constant]] ConstantBuffer<FillData> params;

[shader("compute")]
[numthreads(GROUP_SIZE, 1, 1)]
void fill(uint3 id : SV_DispatchThreadID)
{
    if (id.x < params.count)
        params.output[id.x] = uint(params.weights[id.x % 3] + params.offsets[id.x % 2]);
}
