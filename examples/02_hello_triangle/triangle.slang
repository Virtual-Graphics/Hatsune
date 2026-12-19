struct Vertex
{
    float2 position;
    float3 color;
};

struct Params
{
    Vertex* vertices;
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
    Vertex input = params.vertices[id];
    float angle = 0.3 * sin(params.seconds);
    float s = sin(angle), c = cos(angle);
    float2 rotated = mul(float2x2(c, -s, s, c), input.position);
    float2 aspect = max(float2(params.aspect, 1 / params.aspect), 1);
    Varyings v;
    v.position = float4(0.83 * rotated / aspect, 0, 1);
    v.color = input.color;
    return v;
}

[shader("fragment")]
float4 fragment(Varyings v) : SV_Target
{
    return float4(v.color, 1);
}
