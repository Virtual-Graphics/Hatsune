#include <hatsune/hatsune.slang>

struct Params
{
    uint* visible;
    uint4* commands;
    hatsune::BufferId count;
    uint side;
};
[[vk::push_constant]] ConstantBuffer<Params> params;

// Fixed orthographic camera. +X and +Z face the camera, so only three faces are needed.
static const float2 halfExtent = float2(16, 9);
static const float halfWidth = 0.39;
static const uint vertexCount = 18;

float3 project(float3 p)
{
    return float3(0.75 * (p.x - p.z), 0.4 * (p.x + p.z) - 0.84 * p.y + 1.5,
                  0.5 - (p.x + p.z + p.y) / 128);
}

float3 building(uint id)
{
    float2 cell = float2(id % params.side, id / params.side) - params.side * 0.5;
    uint seed = id * 747796405u + 2891336453u;
    seed = ((seed >> ((seed >> 28) + 4)) ^ seed) * 277803737u;
    float h = 0.6 + 0.22 * float((seed >> 16) % 17);
    if (abs(cell.x) < 2 || abs(cell.y) < 2) h *= 1.6;
    return float3(cell.x, h, cell.y);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void cull(uint index : SV_DispatchThreadID)
{
    if (index >= params.side * params.side) return;
    float3 b = building(index);
    if (abs(b.x + 5) <= 1 || b.z == 4) return; // Canals.

    // Conservative bounds of the projected building, including the roof.
    float3 center = project(float3(b.x, b.y * 0.5, b.z));
    float3 extent = float3(1.5 * halfWidth, 0.8 * halfWidth + 0.42 * b.y, (2 * halfWidth + 0.5 * b.y) / 128);
    if (any(abs(center.xy) > halfExtent + extent.xy) || abs(center.z - 0.5) > 0.5 + extent.z) return;

    uint slot;
    RWByteAddressBuffer::get(params.count).InterlockedAdd(0, 1, slot);
    params.visible[slot] = index;
    // VkDrawIndirectCommand: vertexCount, instanceCount, firstVertex, firstInstance.
    params.commands[slot] = uint4(vertexCount, 1, slot * vertexCount, 0);
}

struct Varyings
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation uint face : TEXCOORD1;
    nointerpolation uint buildingId : TEXCOORD2;
};

[shader("vertex")]
Varyings vertex(uint id : SV_VulkanVertexID)
{
    uint index = params.visible[id / vertexCount];
    float3 b = building(index);
    uint face = (id % vertexCount) / 6;
    float2 corners[6] = {float2(0,0), float2(1,0), float2(0,1), float2(0,1), float2(1,0), float2(1,1)};
    float2 uv = corners[id % 6];
    float2 local = (2 * uv - 1) * halfWidth;
    float3 p = face == 0 ? float3(halfWidth, b.y * uv.y, local.x) :
               face == 1 ? float3(local.x, b.y * uv.y, halfWidth) : float3(local.x, b.y, local.y);
    float3 clip = project(p + float3(b.x, 0, b.z));
    Varyings v;
    v.position = float4(clip.xy / halfExtent, clip.z, 1);
    v.uv = face == 2 ? uv : uv * float2(1, b.y);
    v.face = face;
    v.buildingId = index;
    return v;
}

[shader("fragment")]
float4 fragment(Varyings v) : SV_Target
{
    float t = frac(v.buildingId * 0.618034);
    float3 neon = t > 0.72 ? float3(1, 0.41, 0.36) : float3(0.25, 0.95, 1);
    float3 color;
    if (v.face == 2)
    {
        float2 edge = min(v.uv, 1 - v.uv);
        color = lerp(float3(0.14, 0.18, 0.35), float3(0.47, 0.44, 0.72), t);
        if (min(edge.x, edge.y) < 0.06) color = neon * 0.8;
    }
    else
    {
        color = v.face == 0 ? float3(0.11, 0.09, 0.24) : float3(0.08, 0.18, 0.3);
        float2 windows = v.uv * float2(4, 3);
        float light = frac(dot(floor(windows), float2(0.57, 0.31)) + t);
        if (all(frac(windows) < float2(0.53, 0.42)) && light > 0.47) color += neon * light;
    }
    return float4(color, 1);
}
