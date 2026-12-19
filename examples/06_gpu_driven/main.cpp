#include "city.hpp"
#include <hatsune_shaders/cull.spv.hpp>
#include <hatsune_shaders/city_vs.spv.hpp>
#include <hatsune_shaders/city_fs.spv.hpp>
#include <ppm.hpp>

#include <iostream>
#include <stdexcept>
#include <string_view>

void City::cull(hs::CommandRecorder & cmd, cs::Params params) const
{
    cmd.set_pipeline(culling);
    cmd.push_data(params);
    constexpr auto group = cs::thread_group_size[0];
    cmd.dispatch({(capacity + group - 1) / group, 1, 1});
}

void City::draw(hs::CommandRecorder & cmd, vs::Params params, hs::BufferId commands, hs::BufferId count,
                hs::ImageViewId color, hs::ImageViewId depth) const
{
    auto pass = std::move(cmd).begin_renderpass({
        .color_attachments = {{.image_view = color, .load_op = hs::AttachmentLoadOp::CLEAR, .clear_value = std::array{0.025f, 0.055f, 0.13f, 1.f}}},
        .depth_attachment = hs::RenderAttachmentInfo{.image_view = depth, .load_op = hs::AttachmentLoadOp::CLEAR, .store_op = hs::AttachmentStoreOp::DONT_CARE, .clear_value = hs::DepthValue{1, 0}},
        .render_area = {.width = size.x, .height = size.y},
    });
    pass.set_pipeline(buildings);
    pass.push_data(params);
    pass.draw_indirect_count({.indirect_buffer = commands, .count_buffer = count, .max_draw_count = capacity, .draw_command_stride = stride});
    cmd = std::move(pass).end_renderpass();
}

auto main(int argc, char ** argv) -> int
try
{
    auto mode = argc > 1 ? std::string_view(argv[1]) : "--manual";
    auto path = argc > 2 ? argv[2] : "city.ppm";
    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    if (device.properties().limits.max_draw_indirect_count < capacity)
        return 77;
    constexpr auto pixel_bytes = size.x * size.y * 4;
    City city{
        .device = device,
        .culling = device.create_compute_pipeline({.shader_info = cs::shader_info(), .push_data_size = cs::push_data_size}),
        .buildings = device.create_raster_pipeline({
            .vertex_shader_info = vs::shader_info(),
            .fragment_shader_info = hs::shaders::city_fs::shader_info(),
            .color_attachments = {{.format = color_format}},
            .depth_test = hs::DepthTestInfo{.depth_attachment_format = depth_format, .enable_depth_write = true},
            .push_data_size = vs::push_data_size,
        }),
        .pixels = device.create_buffer({.size = pixel_bytes, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM}),
        .statistics = device.create_buffer({.size = sizeof(hs::u32), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM}),
    };
    if (mode == "--manual")
        city.manual();
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
    else if (mode == "--graph")
        city.graph();
#endif
    else
        throw std::invalid_argument("Unknown or unavailable mode");
    // Statistics are inspected only after rendering, never used to issue draws on the CPU.
    auto count = *device.buffer_host_address_as<hs::u32>(city.statistics).value();
    sample::write_ppm(path, size.x, size.y, {device.buffer_host_address_as<hs::u8>(city.pixels).value(), pixel_bytes});
    std::cout << mode << ": " << count << '/' << capacity << " draws, wrote " << path << '\n';
    return 0;
}
catch (std::exception const & error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
