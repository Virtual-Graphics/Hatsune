#include "bloom.hpp"
#include <hatsune_shaders/horizontal.spv.hpp>
#include <hatsune_shaders/combine.spv.hpp>

#include <cmath>
#include <fstream>
#include <iostream>
#include <string_view>

// CPU input: a neon eclipse. Only the bright strokes cross the bloom threshold.
static void eclipse(hs::u32 * pixels)
{
    for (hs::u32 row = 0; row < height; ++row)
        for (hs::u32 col = 0; col < width; ++col)
        {
            float x = float(col) - width / 2;
            float y = float(row) - height / 2;
            float r = std::hypot(x, y);
            float orbit = std::hypot(x, 4.5f * (y + 0.23f * x));
            auto color = r < 123 ? 0xff160b0a : 0xff231207;
            if (std::abs(r - 123) < 2.0f)
                color = 0xffcfff22;
            if (std::abs(orbit - 262) < 5 && (r > 123 || y + 0.23f * x > 0))
                color = 0xffad43ff;
            if (std::hypot(x + 156, y + 67) < 10)
                color = 0xff52bcff;
            *pixels++ = color;
        }
}

auto main(int argc, char ** argv) -> int
{
    auto mode = argc > 1 ? std::string_view(argv[1]) : "--manual";
    auto path = argc > 2 ? argv[2] : "bloom.ppm";
    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    Bloom bloom{
        .device = device,
        .filter = device.create_compute_pipeline({.shader_info = horizontal::shader_info(), .push_data_size = horizontal::push_data_size}),
        .composite = device.create_compute_pipeline({.shader_info = combine::shader_info(), .push_data_size = combine::push_data_size}),
        .upload = device.create_buffer({.size = bytes, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE}),
        .readback = device.create_buffer({.size = bytes, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM}),
    };
    eclipse(device.buffer_host_address_as<hs::u32>(bloom.upload).value());
    if (mode == "--manual")
        bloom.manual();
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
    else if (mode == "--graph")
        bloom.graph();
    else if (mode == "--mixed")
        bloom.mixed();
#endif
    else
    {
        std::cerr << "Unknown or unavailable mode: " << mode << '\n';
        device.destroy_buffer(bloom.upload);
        device.destroy_buffer(bloom.readback);
        return 1;
    }
    auto rgba = device.buffer_host_address_as<char>(bloom.readback).value();
    std::ofstream file(path, std::ios::binary);
    file << "P6\n"
         << width << ' ' << height << "\n255\n";
    for (hs::u32 i = 0; i < width * height; ++i)
        file.write(rgba + 4 * i, 3);
    file.close();
    device.destroy_buffer(bloom.upload);
    device.destroy_buffer(bloom.readback);
    device.collect_garbage();
    if (!file)
        return 1;
    std::cout << mode << ": wrote " << path << '\n';
}
