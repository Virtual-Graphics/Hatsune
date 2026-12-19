#include <hatsune/hatsune.slang>

struct Params
{
    float4* instances; // center.xy, radius, material index
    hatsune::ImageViewId materials[3];
    hatsune::SamplerId filter;
    float aspect;
};
[[vk::push_constant]] ConstantBuffer<Params> params;

struct Varyings
{
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    nointerpolation uint material : TEXCOORD1;
};

[shader("vertex")]
Varyings vertex(uint id : SV_VertexID, uint instance : SV_InstanceID)
{
    float4 ball = params.instances[instance];
    float2 corners[6] = {float2(-1,-1), float2(1,-1), float2(-1,1), float2(-1,1), float2(1,-1), float2(1,1)};
    float2 corner = corners[id];
    Varyings v;
    v.position = float4(ball.xy + corner * ball.z / float2(params.aspect, 1), 0, 1);
    v.local = corner;
    v.material = uint(ball.w);
    return v;
}

[shader("fragment")]
float4 fragment(Varyings v) : SV_Target
{
    float r2 = dot(v.local, v.local);
    if (r2 > 1) discard;
    float3 n = float3(v.local, sqrt(saturate(1 - r2)));
    float2 uv = 0.5 + 0.48 * asin(n.xy) / 1.5707963;
    // Material selection can vary within a draw. No per-object descriptor updates.
    Texture2D<float4> texture = Texture2D<float4>::get(params.materials[v.material]);
    float3 albedo = texture.SampleLevel(params.filter.get(), uv, 0).rgb;
    float3 light = normalize(float3(-0.45, -0.65, 0.8));
    float specular = pow(saturate(dot(n, normalize(light + float3(0, 0, 1)))), 80);
    float rim = pow(1 - n.z, 2);
    return float4(albedo * (0.25 + 0.75 * saturate(dot(n, light))) + specular + rim * float3(0.35, 0.53, 0.75), 1);
}
