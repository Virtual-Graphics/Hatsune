struct Vertex
{
    float4 position : SV_Position;
    nointerpolation uint marker : COLOR0;
};

struct Payload { uint marker; };
groupshared Payload payload;

[shader("amplification")]
[numthreads(1, 1, 1)]
void launch()
{
    payload.marker = 46;
    DispatchMesh(1, 1, 1, payload);
}

[shader("mesh")]
[outputtopology("triangle")]
[numthreads(1, 1, 1)]
void emitTriangle(
#if WITH_TASK
    in payload Payload input,
#endif
    out vertices Vertex verts[3], out indices uint3 triangles[1])
{
    SetMeshOutputCounts(3, 1);
    for (uint i = 0; i < 3; ++i)
    {
        verts[i].position = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1);
#if WITH_TASK
        verts[i].marker = input.marker;
#else
        verts[i].marker = 39;
#endif
    }
    triangles[0] = uint3(0, 1, 2);
}

[shader("fragment")]
uint shade(Vertex input) : SV_Target
{
    return input.marker;
}
