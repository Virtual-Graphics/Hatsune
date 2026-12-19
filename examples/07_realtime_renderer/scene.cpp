#include "scene.hpp"

#include <cmath>
#include <cstring>
#include <numbers>
#include <vector>

namespace
{
    constexpr float tau = 2 * std::numbers::pi_v<float>;
    enum Material
    {
        lacquer,
        brass,
        glass,
        mint,
        amber,
        porcelain
    };

    // Revolve a cross-section around Y. Tilt the finished ring about X.
    struct Lathe
    {
        std::vector<Float4> vertices;
        float tilt = 0;

        auto point(float r, float y, float a, Material m) const -> Float4
        {
            float z = r * std::sin(a);
            return {r * std::cos(a), y * std::cos(tilt) - z * std::sin(tilt),
                    y * std::sin(tilt) + z * std::cos(tilt), float(m)};
        }

        void surface(float r0, float y0, float r1, float y1, Material m,
                     int segments = 96, float start = 0, float arc = tau)
        {
            for (int i = 0; i < segments; ++i)
            {
                float a = start + arc * i / segments, b = start + arc * (i + 1) / segments;
                auto p = point(r0, y0, a, m), q = point(r1, y1, a, m);
                auto s = point(r0, y0, b, m), t = point(r1, y1, b, m);
                if (r0 > 0)
                    vertices.insert(vertices.end(), {p, q, s});
                if (r1 > 0)
                    vertices.insert(vertices.end(), {s, q, t});
            }
        }

        void ring(float inner, float outer, float y, float thickness, Material m)
        {
            float under = y - thickness;
            surface(inner, y, outer, y, m);
            surface(outer, y, outer, under, m);
            surface(outer, under, inner, under, m);
            if (inner > 0)
                surface(inner, under, inner, y, m);
        }
    };
} // namespace

auto animate(float seconds) -> Poses
{
    return {{
        {0, 0, 0, 0},
        {0, 0, 0, 0.18f * std::sin(0.43f * seconds)},
        {0, 0.08f * std::sin(1.7f * seconds), 0, seconds * 0.6f},
        {0, 0, 0, -0.37f * seconds},
    }};
}

Scene::Scene(hs::Device gpu) : device{gpu}
{
    Lathe lathe;
    hs::u32 first = 0;
    auto finish = [&](int index)
    {
        auto end = static_cast<hs::u32>(lathe.vertices.size());
        meshes[index] = {.vertex_count = end - first, .first_vertex = first};
        first = end;
    };

    // A floating observatory. The pedestal, dial, crystal and orbit move independently.
    lathe.ring(0, 1.48f, -1.15f, 0.17f, lacquer);
    lathe.ring(1.47f, 1.49f, -1.16f, 0.025f, brass);
    lathe.ring(0, 1.34f, -1.32f, 0.045f, mint);
    lathe.surface(1.42f, -1.38f, 1.15f, -1.53f, porcelain);
    lathe.ring(0, 1.15f, -1.53f, 0.065f, brass);
    lathe.ring(0, 0.69f, -1.03f, 0.12f, brass);
    lathe.ring(0, 0.60f, -1.01f, 0.03f, lacquer);
    lathe.ring(0.29f, 0.33f, -1.0f, 0.02f, mint);
    for (int i = 0; i < 72; ++i)
        lathe.surface(i % 6 ? 1.32f : 1.16f, -1.145f, 1.42f, -1.145f, brass, 1, tau * i / 72, 0.013f);
    finish(0);

    lathe.tilt = tau * 0.25f;
    lathe.ring(1.36f, 1.44f, 0.055f, 0.11f, brass);
    lathe.ring(1.395f, 1.41f, 0.06f, 0.01f, amber);
    lathe.ring(1.29f, 1.31f, 0.02f, 0.04f, mint);
    for (int i = 0; i < 96; ++i)
        lathe.surface(1.455f, 0, i % 8 ? 1.50f : 1.61f, 0, i % 8 ? brass : amber, 1, tau * i / 96, 0.011f);
    finish(1);

    lathe.tilt = 0;
    lathe.surface(0, 0.95f, 0.52f, 0.13f, glass, 7);
    lathe.surface(0.52f, 0.13f, 0.44f, -0.20f, glass, 7);
    lathe.surface(0.44f, -0.20f, 0, -0.83f, glass, 7);
    lathe.surface(0.523f, 0.13f, 0.519f, 0.112f, mint, 7);
    finish(2);

    lathe.tilt = 0.42f;
    lathe.ring(0.94f, 0.98f, 0.012f, 0.024f, brass);
    for (int i = 0; i < 5; ++i)
    {
        float a = tau * i / 5;
        lathe.surface(0.96f, 0.078f, 0.96f, -0.078f, amber, 6, a, 0.13f);
        lathe.surface(0.92f, 0, 1.0f, 0, amber, 6, a, 0.13f);
    }
    finish(3);

    constexpr hs::u32 side = 64;
    std::array<hs::u32, side * side> tile{};
    for (hs::u32 y = 0; y < side; ++y)
        for (hs::u32 x = 0; x < side; ++x)
        {
            auto d = std::abs(int(x) - 32) + std::abs(int(y) - 32);
            auto const background = d < 30 ? 0xff402b12 : 0xff211404;
            tile[y * side + x] = d == 32 || d == 29 ? 0xff306db3 : background;
        }
    auto const bytes = lathe.vertices.size() * sizeof(Float4);
    vertices = device.create_buffer({.size = bytes, .name = "orrery mesh"});
    enamel = device.create_image({
        .size = {side, side, 1},
        .usage = hs::ImageUsageFlagBits::SHADER_SAMPLED | hs::ImageUsageFlagBits::TRANSFER_DST,
        .name = "inlay",
    });
    filter = device.create_sampler({.address_mode_u = hs::SamplerAddressMode::REPEAT, .address_mode_v = hs::SamplerAddressMode::REPEAT});
    auto upload = device.create_buffer({.size = bytes + sizeof(tile), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE});
    auto * data = device.buffer_host_address(upload).value();
    std::memcpy(data, lathe.vertices.data(), bytes);
    std::memcpy(data + bytes, tile.data(), sizeof(tile));
    auto commands = device.create_command_recorder({});
    commands.pipeline_image_barrier({
        .dst_access = hs::AccessConsts::TRANSFER_WRITE,
        .image = enamel,
        .layout_operation = hs::ImageLayoutOperation::TO_GENERAL,
    });
    commands.copy_buffer_to_buffer({.src_buffer = upload, .dst_buffer = vertices, .size = bytes});
    commands.copy_buffer_to_image({.src_buffer = upload, .buffer_offset = bytes, .dst_image = enamel, .image_extent = {side, side, 1}});
    commands.pipeline_barrier({
        .src_access = hs::AccessConsts::TRANSFER_WRITE,
        .dst_access = hs::AccessConsts::VERTEX_SHADER_READ | hs::AccessConsts::FRAGMENT_SHADER_READ,
    });
    commands.destroy_buffer_deferred(upload);
    device.submit_commands({.command_lists = std::array{commands.complete_current_commands()}});
}

Scene::~Scene()
{
    device.destroy_sampler(filter);
    device.destroy_image(enamel);
    device.destroy_buffer(vertices);
}
