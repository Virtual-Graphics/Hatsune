#ifndef MARKER
#define MARKER 39
#endif

struct Params { uint* output; };
[[vk::push_constant]] ConstantBuffer<Params> params;

[shader("raygeneration")]
void raygen()
{
    params.output[0] = MARKER;
}
