struct Params
{
    float aspect;
    float seconds;
};
[[vk::push_constant]] ConstantBuffer<Params> params;

struct Varyings
{
    float4 position : SV_Position;
    float3 color : COLOR0;
};

[shader("vertex")]
Varyings vertex(uint id : SV_VertexID)
{
    float3 colors[3] = {float3(0.12, 1, 0.85), float3(1, 0.3, 0.57), float3(0.32, 0.4, 1)};
    float angle = id * 2.0943951 + 0.3 * sin(params.seconds);
    Varyings v;
    v.position = float4(0.83 * float2(sin(angle), -cos(angle)) / max(float2(params.aspect, 1 / params.aspect), 1), 0, 1);
    v.color = colors[id];
    return v;
}

[shader("fragment")]
float4 fragment(Varyings v) : SV_Target
{
    return float4(v.color, 1);
}
