struct Vertex
{
    float4 position : SV_Position;
    float2 screen : TEXCOORD0;
};

[shader("vertex")]
Vertex fullscreen(uint id : SV_VertexID)
{
    Vertex v;
    v.screen = float2(id == 1 ? 3 : -1, id == 2 ? 3 : -1);
    v.position = float4(v.screen, 1, 1);
    return v;
}

[shader("fragment")]
float4 sky(Vertex v) : SV_Target
{
    float2 p = v.screen;
    float d = length((p - float2(0.1875, -0.48)) * float2(16.0 / 9.0, 1));
    float3 color = lerp(float3(0.16, 0.14, 0.38), float3(1, 0.55, 0.47), smoothstep(-1.2, -0.26, p.y));
    color += float3(0.9, 0.45, 0.14) * exp(-3.7 * d);
    color += float3(1, 0.8, 0.65) * (1 - smoothstep(0.105, 0.11, d));
    return float4(color, 1);
}
