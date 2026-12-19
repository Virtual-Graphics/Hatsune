struct Params
{
    uint* emitted;
    uint2 tiles;
    uint showMeshlets;
};
[[vk::push_constant]] ConstantBuffer<Params> params;

static const float lens = 1.25;
static const float farPlane = 38.5;

uint2 tileCoord(uint id) { return uint2(id % params.tiles.x, id / params.tiles.x); }
float2 origin() { return float2(-0.5 * params.tiles.x, 1); }

#if WITH_TASK
// One task group compacts a batch of tile IDs into its own payload.
struct Payload { uint ids[TASK_BATCH_SIZE]; };
groupshared Payload payload;
groupshared uint survivors;

bool intersectsFrustum(uint id)
{
    float2 lo = origin() + tileCoord(id);
    float2 hi = lo + 1;
    // Only reject whole tiles outside the left, right or far plane. Height
    // doesn't affect these three tests, so no height samples are needed yet.
    return lo.y <= farPlane && lens * lo.x <= hi.y && lens * hi.x >= -hi.y;
}

[shader("amplification")]
[numthreads(TASK_BATCH_SIZE, 1, 1)]
void cull(uint3 group : SV_GroupID, uint lane : SV_GroupIndex)
{
    if (lane == 0) survivors = 0;
    GroupMemoryBarrierWithGroupSync();
    uint id = group.x * TASK_BATCH_SIZE + lane;
    if (id < params.tiles.x * params.tiles.y && intersectsFrustum(id))
    {
        uint slot;
        InterlockedAdd(survivors, 1, slot);
        payload.ids[slot] = id;
    }
    GroupMemoryBarrierWithGroupSync();
    DispatchMesh(survivors, 1, 1, payload);
}
#endif

float hash(float2 p)
{
    float3 q = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

float noise(float2 p)
{
    float2 cell = floor(p), f = smoothstep(0, 1, frac(p));
    return lerp(lerp(hash(cell), hash(cell + float2(1, 0)), f.x),
                lerp(hash(cell + float2(0, 1)), hash(cell + 1), f.x), f.y);
}

float elevation(float2 p)
{
    float river = abs(p.x - 0.085 * p.y - 1.35 * sin(p.y * 0.42));
    float slope = saturate((river - 0.5) / (2.6 + 0.18 * p.y));
    float ridge = 1 - abs(2 * noise(0.28 * p) - 1);
    float rock = 0.75 * ridge + 0.5 * noise(0.76 * p) + 0.18 * noise(2.5 * p);
    return max(0.0, (slope * (0.72 + rock) - 0.38) * (0.55 + 0.16 * p.y));
}

struct Vertex
{
    float4 position : SV_Position;
    float3 world : TEXCOORD0;
    nointerpolation uint tile : TEXCOORD1;
};

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(64, 1, 1)]
void emitTile(uint3 group : SV_GroupID, uint lane : SV_GroupIndex,
#if WITH_TASK
              in payload Payload input,
#endif
              out vertices Vertex vertices[64], out indices uint3 triangles[98])
{
#if WITH_TASK
    uint id = input.ids[group.x]; // group.x is local to this DispatchMesh.
#else
    uint id = group.x;
#endif
    SetMeshOutputCounts(64, 98);
    if (lane == 0) params.emitted[id] = 1;

    // The same integer lattice coordinate on both sides of a tile boundary
    // gives bit-identical positions without a shared vertex buffer.
    uint2 grid = tileCoord(id) * 7 + uint2(lane % 8, lane / 8);
    float2 xz = origin() + float2(grid) / 7.0;
    float h = elevation(xz);
    float depth = (xz.y - 1) * farPlane / (farPlane - 1);
    vertices[lane].position = float4(lens * xz.x, lens * (16.0 / 9.0) * (2.6 - h) - 0.24 * xz.y, depth, xz.y);
    vertices[lane].world = float3(xz.x, h, xz.y);
    vertices[lane].tile = id;
    if (lane < 49)
    {
        uint base = (lane / 7) * 8 + lane % 7;
        triangles[2 * lane] = base + uint3(0, 8, 1);
        triangles[2 * lane + 1] = base + uint3(1, 8, 9);
    }
}

[shader("fragment")]
float4 shade(Vertex v) : SV_Target
{
    float3 p = v.world;
    float3 n = normalize(cross(ddy(p), ddx(p)));
    if (n.y < 0) n = -n;
    float diffuse = saturate(dot(n, normalize(float3(0.72, 0.42, 0.55))));
    if (params.showMeshlets != 0)
    {
        float3 tint = 0.6 + 0.4 * cos(v.tile * 2.4 + float3(0, 2.1, 4.2));
        return float4(tint * (0.65 + 0.35 * diffuse), 1);
    }
    float3 color;
    if (p.y < 0.001)
    {
        float ripple = hash(floor(p.xz * float2(6, 57)));
        float glint = exp(-abs(p.x / p.z - 0.15) * 17) * ripple * ripple;
        color = lerp(float3(0.035, 0.14, 0.26), float3(0.12, 0.69, 0.72), saturate(p.z / 18));
        color += float3(1.05, 0.6, 0.23) * glint + ripple * 0.045;
    }
    else
    {
        float snow = smoothstep(3.0, 5.6, p.y + 1.7 * n.y);
        float3 shadow = lerp(float3(0.06, 0.08, 0.19), float3(0.48, 0.54, 0.83), snow);
        float3 light = lerp(float3(0.75, 0.29, 0.23), float3(1.05, 0.9, 0.72), snow);
        color = lerp(shadow, light, diffuse * diffuse);
    }
    float mist = smoothstep(5, 43, p.z) * 0.85;
    return float4(lerp(color, float3(1, 0.64, 0.57), mist), 1);
}
