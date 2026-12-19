#include "renderer.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

auto main() -> int
try
{
    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    Pipelines pipelines(device);
    Scene scene(device);
    // Odd dimensions force partial workgroups. Reuse both slots without rebuilding.
    constexpr hs::Extent2D size{383, 217};
    Frame a(scene, pipelines, size), b(scene, pipelines, size);
    a.render({});
    b.render({.seconds = 1.1f});
    auto const still = a.pixels();
    auto const animated = b.pixels();
    int crystal = 0, changed = 0;
    for (hs::u32 y = 0; y < size.y; ++y)
        for (hs::u32 x = 0; x < size.x; ++x)
        {
            auto const i = 4 * (y * size.x + x);
            if (still[i + 3] != 255 || animated[i + 3] != 255)
                throw std::runtime_error("Tone mapping did not cover the entire frame");
            // The crystal uses a non-zero first_vertex. The sky must not overwrite it.
            if (x >= 170 && x < 214 && y >= 78 && y < 126 && still[i + 1] > still[i] + 65 && still[i + 2] > 130)
                ++crystal;
            if (std::abs(still[i + 1] - animated[i + 1]) > 16)
                ++changed;
        }
    // A clear or missing sky would also produce a dark frame: probe sun and lake.
    auto const sun = 4 * (50 * size.x + 82);
    auto const water = 4 * (195 * size.x + 315);
    std::cout << device.properties().device_name << ": crystal=" << crystal << ", motion=" << changed
              << ", sun=" << int(still[sun]) << ", water=" << int(still[water]) << '\n';
    if (crystal < 500 || changed < 700 || still[sun] < 215 || still[water] > 80)
        return 1;
    auto const reference = std::vector<hs::u8>(still.begin(), still.end());
    a.render({.exposure = 0.25f});
    b.render({});
    if (a.pixels()[0] + 30 >= reference[0] || !std::ranges::equal(b.pixels(), reference))
        throw std::runtime_error("Replayed frames used stale exposure or poses");
    return 0;
}
catch (std::exception const & error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
