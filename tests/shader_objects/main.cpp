#include <hatsune/hatsune.hpp>
#include <hatsune/utils/pipeline_manager.hpp>

#include <iostream>

namespace hs = hatsune;

struct Params
{
    hs::ImageViewId color;
    hs::SamplerId filter;
    hs::ImageViewId storage;
    hs::BufferId result;
    hs::u32 marker;
    hs::u32 bias;
};

auto main() -> int
{
    auto instance = hs::create_instance({});
    // Fill each heap partition exactly, exercising a final partial resource page.
    auto const selected = instance.try_choose_device({}, {
        .max_allowed_images = 3,
        .max_allowed_buffers = 1,
        .max_allowed_samplers = 1,
        .max_allowed_acceleration_structures = 1,
    });
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    std::cout << "Device: " << device.properties().device_name << std::endl;
    auto manager = hs::PipelineManager({.device = device, .root_paths = {HATSUNE_SAMPLE_PATH}});
    auto const source = hs::ShaderFile{"triangle.slang"};
    auto raster = manager.add_raster_pipeline({
        .vertex_shader_info = hs::ShaderCompileInfo{.source = source, .entry_point = "vertex"},
        .fragment_shader_info = hs::ShaderCompileInfo{.source = source, .entry_point = "fragment"},
        .color_attachments = {{.format = hs::Format::R8G8B8A8_UNORM}},
        .push_data_size = sizeof(Params),
    });
    auto compute = manager.add_compute_pipeline({.source = source, .entry_point = "sampleColor", .push_data_size = sizeof(Params)});
    if (raster.is_err() || compute.is_err())
    {
        std::cerr << raster.message() << compute.message() << '\n';
        return 1;
    }
    auto const color = device.create_image({
        .size = {4, 4, 1},
        .usage = hs::ImageUsageFlagBits::COLOR_ATTACHMENT | hs::ImageUsageFlagBits::SHADER_SAMPLED,
    });
    auto const sampled = device.create_image_view({.image = color});
    auto const storage = device.create_image({
        .format = hs::Format::R32_UINT,
        .size = {1, 1, 1},
        .usage = hs::ImageUsageFlagBits::SHADER_STORAGE | hs::ImageUsageFlagBits::TRANSFER_SRC,
    });
    auto const sampler = device.create_sampler({});
    auto const output = device.create_buffer({.size = 8, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
    Params const params{sampled, sampler, storage.default_view(), output, 39, 7};
    auto recorder = device.create_command_recorder({});
    recorder.pipeline_image_barrier({.dst_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE, .image = color, .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
    recorder.pipeline_image_barrier({.dst_access = hs::AccessConsts::COMPUTE_SHADER_WRITE, .image = storage, .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
    auto render = std::move(recorder).begin_renderpass({
        .color_attachments = {{.image_view = color.default_view()}},
        .render_area = {.width = 4, .height = 4},
    });
    render.set_pipeline(*raster.value());
    render.push_data(params);
    render.draw({.vertex_count = 3});
    recorder = std::move(render).end_renderpass();
    recorder.pipeline_barrier({.src_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE, .dst_access = hs::AccessConsts::COMPUTE_SHADER_READ});
    recorder.set_pipeline(*compute.value());
    recorder.push_data(params);
    recorder.dispatch({1, 1, 1});
    recorder.pipeline_barrier({.src_access = hs::AccessConsts::COMPUTE_SHADER_WRITE, .dst_access = hs::AccessConsts::TRANSFER_READ});
    recorder.copy_image_to_buffer({.src_image = storage, .image_extent = {1, 1, 1}, .dst_buffer = output, .buffer_offset = 4});
    recorder.pipeline_barrier({.src_access = hs::AccessConsts::TRANSFER_WRITE | hs::AccessConsts::COMPUTE_SHADER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
    auto const index = device.submit_commands({.command_lists = std::array{recorder.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
    auto const * values = device.buffer_host_address_as<hs::u32>(output).value();
    std::cout << "sampled=" << values[0] << " storage=" << values[1] << '\n';
    bool const passed = values[0] == 39 && values[1] == 46;
    device.destroy_buffer(output);
    device.destroy_sampler(sampler);
    device.destroy_image_view(sampled);
    device.destroy_image(color);
    device.destroy_image(storage);
    device.collect_garbage();
    return passed ? 0 : 1;
}
