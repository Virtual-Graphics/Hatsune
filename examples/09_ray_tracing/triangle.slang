#include <hatsune/hatsune.slang>

struct Params
{
    hatsune::TlasId tlas;
    uint* results;
};

[[vk::push_constant]] ConstantBuffer<Params> params;

RayDesc cameraRay(uint x)
{
    RayDesc ray;
    ray.Origin = float3(2.0 * x, 0, -1);
    ray.Direction = float3(0, 0, 1);
    ray.TMin = 0.001;
    ray.TMax = 10;
    return ray;
}

struct Payload { uint value; };

[shader("raygeneration")]
void raygen()
{
    uint x = DispatchRaysIndex().x;
    Payload payload = {0};
    TraceRay(params.tlas.get(), RAY_FLAG_NONE, 0xff, 0, 1, 0, cameraRay(x), payload);
    params.results[x] = payload.value;
}

[shader("miss")]
void miss(inout Payload payload)
{
    payload.value = 7;
}

[shader("closesthit")]
void closestHit(inout Payload payload, BuiltInTriangleIntersectionAttributes attributes)
{
    payload.value = 39;
}

[shader("closesthit")]
void secondMaterial(inout Payload payload, BuiltInTriangleIntersectionAttributes attributes)
{
    payload.value = 23;
}

[shader("compute")]
[numthreads(2, 1, 1)]
void query(uint3 id : SV_DispatchThreadID)
{
    RayQuery<RAY_FLAG_NONE> q;
    q.TraceRayInline(params.tlas.get(), RAY_FLAG_NONE, 0xff, cameraRay(id.x));
    while (q.Proceed()) {}
    params.results[id.x] = q.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 39 : 7;
}
