#include <hatsune/hatsune.slang>

struct Params
{
#if USE_IMAGE
    hatsune::ImageViewId destination;
#elif USE_BINDLESS
    hatsune::BufferId destination;
#else
    uint* destination;
#endif
};

[[vk::push_constant]] ConstantBuffer<Params> params;

[shader("compute")]
[numthreads(32, 1, 1)]
void fill(uint3 id : SV_DispatchThreadID)
{
    uint value = 3 * id.x + 39;
#if USE_IMAGE
    RWTexture2D<uint>::get_formatted(params.destination)[id.xy] = value;
#elif USE_BINDLESS
    RWByteAddressBuffer::get(params.destination).Store(4 * id.x, value);
#else
    params.destination[id.x] = value;
#endif
}
