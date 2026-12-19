#include <hatsune/hatsune.slang>
#include <value.slang>

struct Params { hatsune::BufferId destination; };
[[vk::push_constant]] ConstantBuffer<Params> params;

[shader("compute")]
[numthreads(1, 1, 1)]
void run()
{
    RWByteAddressBuffer::get(params.destination).Store(0, value);
}
