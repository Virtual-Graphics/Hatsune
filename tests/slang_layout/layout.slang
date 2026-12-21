#include "records.slang"

struct Data
{
    uint* output;
    Transform transform;
    uint offsets[2][3];
    Item items[2];
    Table* table;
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
    Record record = params.table->records[1];
    params.output[5] = uint(record.transforms[2].rows[1][0]);
    params.output[6] = uint(record.transforms[1].columns[1][0][2]);
    params.output[7] = record.items[1].bias + record.tag;
    params.output[8] = record.values[1];
}
