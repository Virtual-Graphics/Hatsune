#ifndef MARKER
#define MARKER 39
#endif

#ifndef ELEMENT
#define ELEMENT uint
#endif

struct Params { ELEMENT* output; };
[[vk::push_constant]] ConstantBuffer<Params> params;

[shader("raygeneration")]
void raygen()
{
    params.output[0] = MARKER;
}
