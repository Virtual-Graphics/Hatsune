#include <hatsune/hatsune.slang>

struct Item
{
    hatsune::BufferId buffer;
    uint bias;
};

struct Transform
{
    float2x3 implicitOrder;
#if CHANGE_STORAGE
    column_major float3x2 rows;
#else
    row_major float3x2 rows;
#endif
    column_major float2x3 columns[2];
};

struct Data
{
    uint* output;
    Transform transform;
    uint offsets[2][3];
    Item items[2];
};

[[vk::push_constant]] ConstantBuffer<Data> params;

[shader("compute")]
[numthreads(1, 1, 1)]
void inspectLayout()
{
    params.output[0] = uint(params.transform.implicitOrder[0][2]);
    params.output[1] = uint(params.transform.rows[2][0]);
    params.output[2] = uint(params.transform.columns[1][1][0]);
    params.output[3] = params.offsets[1][1] + params.items[0].bias;
    params.output[4] = params.items[1].buffer.device_address() == uint64_t(params.output) ? params.items[1].bias : 0;
}
