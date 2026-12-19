#include <hatsune/hatsune.slang>

struct Camera
{
    float yaw;
    float pitch;
    float distance;
    float aspect;
};

struct DrawParams
{
    float* vertices;
    hatsune::BufferId poses;
    hatsune::ImageViewId enamel;
    hatsune::SamplerId filter;
    Camera camera;
    uint objectIndex;
};
[[vk::push_constant]] ConstantBuffer<DrawParams> params;

// Keep the dial in view even when the framebuffer is taller than it is wide.
float lens() { return 2.55 * min(params.camera.aspect, 1.0); }

struct Basis
{
    float3 right, up, back;
};

Basis cameraBasis()
{
    float a = params.camera.yaw, b = params.camera.pitch;
    Basis c;
    c.back = float3(sin(a) * cos(b), sin(b), cos(a) * cos(b));
    c.right = float3(cos(a), 0, -sin(a));
    c.up = cross(c.back, c.right);
    return c;
}

struct Varyings
{
    float4 clip : SV_Position;
    float3 world : TEXCOORD0;
    nointerpolation uint material : TEXCOORD1;
};

[shader("vertex")]
// first_vertex indexes a shared mesh buffer; we need the absolute Vulkan index.
Varyings vertex(uint index : SV_VulkanVertexID)
{
    float4 v = ((float4*)params.vertices)[index];
    float4 pose = ByteAddressBuffer::get(params.poses).Load<float4>(params.objectIndex * 16);
    float s = sin(pose.w), c = cos(pose.w);
    float3 p = float3(c * v.x - s * v.z, v.y, s * v.x + c * v.z) + pose.xyz;
    Basis camera = cameraBasis();
    float z = params.camera.distance - dot(p, camera.back);
    Varyings o;
    o.clip = float4(lens() * dot(p, camera.right) / params.camera.aspect, -lens() * dot(p, camera.up) - 0.03 * z, z - 0.05, z);
    o.world = p;
    o.material = uint(v.w);
    return o;
}

[shader("fragment")]
float4 shade(Varyings i) : SV_Target
{
    float3 p = i.world;
    float3 n = normalize(cross(ddy(p), ddx(p)));
    float3 v = normalize(cameraBasis().back * params.camera.distance - p);
    if (dot(n, v) < 0) n = -n;
    float3 l = normalize(float3(-0.55, 0.78, 0.32));
    float3 r = reflect(-v, n);
    float rim = pow(1 - saturate(dot(n, v)), 3);
    float spec = pow(saturate(dot(r, l)), 58);
    float diffuse = saturate(dot(n, l));
    float3 light = float3(0.16, 0.22, 0.32) + diffuse * float3(1.12, 0.98, 0.74);
    float3 color;
    switch (i.material)
    {
        case 0: // Dark lacquer with a tiled inlay on upward-facing surfaces.
        {
            float3 inlay = Texture2D<float4>::get(params.enamel).SampleLevel(params.filter.get(), p.xz * 1.6, 0).rgb;
            color = lerp(float3(0.021, 0.042, 0.078), inlay, saturate(n.y)) * light;
            color += 0.10 * rim + 0.55 * spec;
            break;
        }
        case 1: // Brushed brass, lit by a warm key and a cool horizon.
        {
            float stripe = smoothstep(0.45, 1.0, cos(7 * r.y + 1.4));
            color = float3(1, 0.51, 0.16) * (0.08 + 0.36 * diffuse + 1.25 * stripe + 0.8 * rim + 3.0 * spec);
            break;
        }
        case 2: // Faceted core.
        {
            float cut = 0.5 + 0.5 * sin(7 * r.x + 4 * r.z + 3.6 * p.y);
            float flare = pow(saturate(1 - length(p - float3(0, 0.13, 0))), 4);
            float reflection = smoothstep(0.96, 1, cos(9 * r.y + r.x * 7 - 5 * p.y));
            float glint = pow(saturate(dot(r, normalize(float3(0.65, 0.5, -0.6)))), 16);
            color = lerp(float3(0.004, 0.025, 0.11), float3(0.0, 1.6, 1.35), cut * cut * (0.5 + 0.5 * diffuse));
            color += (rim + glint + 0.12 * reflection) * float3(0.34, 2.5, 2.8) + spec * 5;
            color += float3(0.02, 3, 2) * flare;
            break;
        }
        case 3: color = float3(0.06, 3.0, 2.5); break;
        case 4: color = float3(4.0, 1.35, 0.26); break;
        default: color = float3(0.72, 0.84, 0.88) * light + 0.5 * spec; break;
    }
    // Light cast by the hovering core onto the pedestal.
    color += float3(0.0, 0.28, 0.24) * exp(-1.6 * dot(p.xz, p.xz)) * saturate(n.y);
    return float4(color, 1);
}

struct SkyVertex
{
    float4 clip : SV_Position;
    float3 ray : TEXCOORD0;
};

[shader("vertex")]
SkyVertex horizon(uint id : SV_VertexID)
{
    float2 uv = float2(id == 1 ? 3 : -1, id == 2 ? 3 : -1);
    Basis camera = cameraBasis();
    SkyVertex o;
    o.clip = float4(uv, 1, 1);
    o.ray = -lens() * camera.back + uv.x * params.camera.aspect * camera.right - (uv.y + 0.03) * camera.up;
    return o;
}

float hash(float2 p)
{
    float3 q = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}

float ridge(float x)
{
    float a = 0.055, h = 0;
    for (int k = 0; k < 7; ++k)
    {
        h += a * abs(frac(x) * 2 - 1);
        a *= 0.52;
        x = x * 2.21 + 0.57;
    }
    return h;
}

[shader("fragment")]
float4 sky(SkyVertex i) : SV_Target
{
    float3 ray = normalize(i.ray);
    float az = atan2(ray.x, -ray.z);
    float h = ray.y + 0.115;
    float3 sun = normalize(float3(-0.39, -0.008, -1));
    float d = length(ray - sun);
    float3 color = lerp(float3(0.015, 0.027, 0.095), float3(0.66, 0.28, 0.31), exp(-max(0.0, h) * 8));
    color += float3(1.6, 0.43, 0.12) * exp(-5 * d);
    color += float3(4.1, 2.4, 0.95) * (1 - smoothstep(0.061, 0.063, d));
    float2 cell = float2(az, ray.y) * 80 + float2(920.4, 421.5);
    float star = hash(floor(cell));
    color += step(0.966, star) * smoothstep(0.08, 0.32, h) * exp(-85 * dot(frac(cell)-0.5, frac(cell)-0.5));
    for (int layer = 0; layer < 3; ++layer)
    {
        float edge = ridge(az * (5 - layer) + layer * 8.17) - 0.026 * layer;
        float3 rock = lerp(float3(0.018, 0.034, 0.072), float3(0.31, 0.13, 0.16), exp(-0.88 * layer - 2.0 * d));
        color = lerp(color, rock, 1 - smoothstep(edge, edge + 0.002, h));
    }
    if (h < -0.025)
    {
        float ripple = hash(floor(float2(az * 33 + sin(310 * h) * 3, h * 370)) + 31.75);
        color = lerp(float3(0.045, 0.078, 0.13), float3(0.003, 0.009, 0.027), saturate(-h * 2.2));
        color += float3(1.7, 0.56, 0.19) * exp(-abs(az + 0.37) * 13 + 4 * h) * ripple * ripple;
    }
    return float4(color, 1);
}
