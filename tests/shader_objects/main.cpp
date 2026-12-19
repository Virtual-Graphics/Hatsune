#include <hatsune/hatsune.hpp>
#ifdef HATSUNE_OFFLINE
#include <hatsune_shaders/sample_color.spv.hpp>
#include <hatsune_shaders/triangle_vertex.spv.hpp>
#include <hatsune_shaders/triangle_fragment.spv.hpp>
#else
#include <hatsune/utils/pipeline_manager.hpp>
#include <hatsune_shaders/sample_color.hpp>
#endif

#include <iostream>

namespace hs = hatsune;

using Params = hs::shaders::sample_color::Params;
static_assert(hs::shaders::sample_color::heap_bindings == std::array{1u, 2u, 3u, 4u});
static_assert(hs::shaders::sample_color::thread_group_size == std::array{1u, 1u, 1u});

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
    if (instance.try_choose_device({}, {.max_allowed_buffers = 0}) ||
        instance.try_choose_device({}, {.max_allowed_images = 0}) ||
        instance.try_choose_device({}, {.max_allowed_samplers = (1u << 20) + 1}))
    {
        std::cerr << "Device selection accepted an invalid descriptor heap capacity\n";
        return 1;
    }
    auto device = instance.create_device(*selected);
    std::cout << "Device: " << device.properties().device_name << std::endl;
#ifdef HATSUNE_OFFLINE
    auto raster = device.create_raster_pipeline({
        .vertex_shader_info = hs::shaders::triangle_vertex::shader_info(),
        .fragment_shader_info = hs::shaders::triangle_fragment::shader_info(),
        .color_attachments = {{.format = hs::Format::R8G8B8A8_UNORM}},
        .push_data_size = sizeof(Params),
    });
    auto compute = device.create_compute_pipeline({
        .shader_info = hs::shaders::sample_color::shader_info(),
        .push_data_size = sizeof(Params),
    });
#else
    auto manager = hs::PipelineManager({.device = device, .root_paths = {HATSUNE_SAMPLE_PATH, HATSUNE_SHADER_INCLUDE_DIR}});
    auto const source = hs::ShaderFile{"triangle.slang"};
    namespace sample = hs::shaders::sample_color;
    auto raster_result = manager.add_raster_pipeline({
        .vertex_shader_info = hs::ShaderCompileInfo{.source = source, .entry_point = "vertex", .expected_push_layout = sample::push_layout},
        .fragment_shader_info = hs::ShaderCompileInfo{.source = source, .entry_point = "fragment", .expected_push_layout = sample::push_layout},
        .color_attachments = {{.format = hs::Format::R8G8B8A8_UNORM}},
        .push_data_size = sizeof(Params),
    });
    auto compute_result = manager.add_compute_pipeline({
        .source = source, .entry_point = sample::source_entry,
        .expected_push_layout = sample::push_layout,
        .expected_thread_group_size = sample::thread_group_size,
        .push_data_size = sizeof(Params),
    });
    if (raster_result.is_err() || compute_result.is_err())
    {
        std::cerr << raster_result.message() << compute_result.message() << '\n';
        return 1;
    }
    auto & raster = *raster_result.value();
    auto & compute = *compute_result.value();
#endif
    auto const metadata_only = [](hs::ShaderInfo const & shader)
    {
        return shader.byte_code == nullptr && shader.byte_code_size == 0 && !shader.entry_point.view().empty();
    };
    if (!metadata_only(raster.info().vertex_shader_info.value()) || !metadata_only(raster.info().fragment_shader_info.value()) ||
        !metadata_only(compute.info().shader_info) || raster.info().push_data_size != sizeof(Params) || compute.info().push_data_size != sizeof(Params))
    {
        std::cerr << "Pipeline metadata invalid or still references borrowed SPIR-V\n";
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
    render.set_pipeline(raster);
    render.push_data(params);
    render.draw({.vertex_count = 3});
    recorder = std::move(render).end_renderpass();
    recorder.pipeline_barrier({.src_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE, .dst_access = hs::AccessConsts::COMPUTE_SHADER_READ});
    recorder.set_pipeline(compute);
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
