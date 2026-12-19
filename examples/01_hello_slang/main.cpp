#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/mandelbrot.spv.hpp>

#include <fstream>
#include <iostream>

namespace hs = hatsune;
namespace shader = hs::shaders::mandelbrot;

auto main(int argc, char ** argv) -> int
{
    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    auto pipeline = device.create_compute_pipeline({
        .shader_info = shader::shader_info(),
        .push_data_size = shader::push_data_size,
    });

    // Deliberately not multiples of the workgroup size. Guard the edges in Slang.
    constexpr hs::u32 width = 801, height = 451;
    auto pixels = device.create_buffer({
        .size = width * height * sizeof(hs::u32),
        .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM,
    });
    auto commands = device.create_command_recorder({});
    commands.set_pipeline(pipeline);
    commands.push_data(shader::Params{.pixels = device.device_address(pixels).value(), .size = {width, height}});
    constexpr auto group = shader::thread_group_size;
    commands.dispatch({(width + group[0] - 1) / group[0], (height + group[1] - 1) / group[1], 1});
    commands.pipeline_barrier({.src_access = hs::AccessConsts::COMPUTE_SHADER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
    auto index = device.submit_commands({.command_lists = std::array{commands.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});

    auto path = argc > 1 ? argv[1] : "mandelbrot.ppm";
    std::ofstream file(path, std::ios::binary);
    file << "P6\n"
         << width << ' ' << height << "\n255\n";
    auto data = device.buffer_host_address_as<hs::u32>(pixels).value();
    for (hs::u32 i = 0; i < width * height; ++i)
        file.put(char(data[i])).put(char(data[i] >> 8)).put(char(data[i] >> 16));
    file.close();
    device.destroy_buffer(pixels);
    device.collect_garbage();
    if (!file)
        return 1;
    std::cout << "Wrote " << path << " on " << device.properties().device_name << '\n';
}
