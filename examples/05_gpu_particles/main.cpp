#include "particles.hpp"
#include <hatsune_shaders/advance.spv.hpp>
#include <hatsune_shaders/resolve.spv.hpp>
#include <ppm.hpp>

#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

auto main(int argc, char ** argv) -> int
try
{
    auto mode = argc > 1 ? std::string_view(argv[1]) : "--manual";
    auto path = argc > 2 ? argv[2] : "galaxy.ppm";
    hs::u32 steps = 12;
    if (argc > 3)
    {
        std::string_view text = argv[3];
        auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), steps);
        if (error != std::errc{} || end != text.data() + text.size() || steps < 1 || steps > 120)
            throw std::invalid_argument("Expected 1 to 120 simulation steps");
    }
    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    Galaxy galaxy{
        .device = device,
        .simulate = device.create_compute_pipeline({.shader_info = advance::shader_info(), .push_data_size = advance::push_data_size}),
        .shade = device.create_compute_pipeline({.shader_info = resolve::shader_info(), .push_data_size = resolve::push_data_size}),
        .positions = device.create_buffer({.size = count * 2 * sizeof(float)}),
        .pixels = device.create_buffer({.size = bytes, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM}),
    };
    if (mode == "--manual")
        galaxy.manual(steps);
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
    else if (mode == "--graph")
        galaxy.graph(steps);
#endif
    else
        throw std::invalid_argument("Unknown or unavailable mode");
    sample::write_ppm(path, width, height, {device.buffer_host_address_as<hs::u8>(galaxy.pixels).value(), bytes});
    std::cout << mode << ": " << steps << " steps, wrote " << path << '\n';
    return 0;
}
catch (std::exception const & error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
