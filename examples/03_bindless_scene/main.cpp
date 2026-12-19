#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/scene_vs.spv.hpp>
#include <hatsune_shaders/scene_fs.spv.hpp>

#include <array>
#include <cstring>
#include <fstream>
#include <iostream>

namespace hs = hatsune;
namespace vs = hs::shaders::scene_vs;

auto main(int argc, char ** argv) -> int
{
    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    constexpr hs::u32 width = 900, height = 600;
    constexpr auto format = hs::Format::R8G8B8A8_UNORM;
    auto pipeline = device.create_raster_pipeline({
        .vertex_shader_info = vs::shader_info(),
        .fragment_shader_info = hs::shaders::scene_fs::shader_info(),
        .color_attachments = {{.format = format}},
        .push_data_size = vs::push_data_size,
    });
    auto target = device.create_image({.format = format, .size = {width, height, 1}, .usage = hs::ImageUsageFlagBits::COLOR_ATTACHMENT | hs::ImageUsageFlagBits::TRANSFER_SRC});
    auto readback = device.create_buffer({.size = width * height * 4, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});

    // The second row reuses the same three textures in a different order.
    constexpr float balls[][4] = {
        {-2.f / 3, -0.5f, 0.43f, 0},
        {0, -0.5f, 0.43f, 1},
        {2.f / 3, -0.5f, 0.43f, 2},
        {-2.f / 3, 0.5f, 0.36f, 2},
        {0, 0.5f, 0.36f, 0},
        {2.f / 3, 0.5f, 0.36f, 1},
    };
    auto instances = device.create_buffer({.size = sizeof(balls), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE});
    std::memcpy(device.buffer_host_address(instances).value(), balls, sizeof(balls));
    auto sampler = device.create_sampler({});
    vs::Params params{.instances = device.device_address(instances).value(), .filter = sampler, .aspect = float(width) / height};

    constexpr hs::u32 side = 128, texels = side * side;
    constexpr hs::u32 colors[] = {0xffc7ea20, 0xff885aff, 0xffff874b};
    std::array<hs::ImageId, std::size(colors)> textures;
    auto upload = device.create_buffer({.size = sizeof(colors) * texels, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE});
    auto pixels = device.buffer_host_address_as<hs::u32>(upload).value();
    auto cmd = device.create_command_recorder({});
    for (hs::u32 i = 0; i < textures.size(); ++i)
    {
        for (hs::u32 y = 0; y < side; ++y)
            for (hs::u32 x = 0; x < side; ++x)
            {
                bool accent = false;
                if (i == 0)
                    accent = (x + y) % 24 < 4;
                else if (i == 1)
                    accent = (x / 20 + y / 20) % 2 == 1;
                else
                    accent = x % 18 < 5 && y % 18 < 5;
                pixels[i * texels + y * side + x] = accent ? 0xffeeeee0 : colors[i];
            }
        textures[i] = device.create_image({.format = format, .size = {side, side, 1}, .usage = hs::ImageUsageFlagBits::TRANSFER_DST | hs::ImageUsageFlagBits::SHADER_SAMPLED});
        params.materials[i] = textures[i].default_view();
        cmd.pipeline_image_barrier({.dst_access = hs::AccessConsts::TRANSFER_WRITE, .image = textures[i], .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
        cmd.copy_buffer_to_image({.src_buffer = upload, .buffer_offset = i * texels * 4, .dst_image = textures[i], .image_extent = {side, side, 1}});
    }
    cmd.pipeline_barrier({.src_access = hs::AccessConsts::TRANSFER_WRITE, .dst_access = hs::AccessConsts::FRAGMENT_SHADER_READ});
    cmd.pipeline_image_barrier({.dst_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE, .image = target, .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
    auto pass = std::move(cmd).begin_renderpass({
        .color_attachments = {{.image_view = target.default_view(), .load_op = hs::AttachmentLoadOp::CLEAR, .clear_value = std::array{0.04f, 0.05f, 0.11f, 1.f}}},
        .render_area = {.width = width, .height = height},
    });
    pass.set_pipeline(pipeline);
    pass.push_data(params);
    pass.draw({.vertex_count = 6, .instance_count = std::size(balls)});
    cmd = std::move(pass).end_renderpass();
    cmd.pipeline_barrier({.src_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE, .dst_access = hs::AccessConsts::TRANSFER_READ});
    cmd.copy_image_to_buffer({.src_image = target, .image_extent = {width, height, 1}, .dst_buffer = readback});
    cmd.pipeline_barrier({.src_access = hs::AccessConsts::TRANSFER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
    auto index = device.submit_commands({.command_lists = std::array{cmd.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});

    auto path = argc > 1 ? argv[1] : "materials.ppm";
    auto rgba = device.buffer_host_address_as<char>(readback).value();
    std::ofstream file(path, std::ios::binary);
    file << "P6\n"
         << width << ' ' << height << "\n255\n";
    for (hs::u32 i = 0; i < width * height; ++i)
        file.write(rgba + 4 * i, 3);
    file.close();
    device.destroy_buffer(readback);
    device.destroy_buffer(upload);
    device.destroy_buffer(instances);
    device.destroy_sampler(sampler);
    for (auto texture : textures)
        device.destroy_image(texture);
    device.destroy_image(target);
    device.collect_garbage();
    if (!file)
        return 1;
    std::cout << "Wrote " << path << " (6 instances, 3 textures, 1 draw)\n";
}
