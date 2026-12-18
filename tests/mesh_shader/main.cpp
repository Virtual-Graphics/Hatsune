#include <hatsune/hatsune.hpp>
#ifdef HATSUNE_OFFLINE
#include <hatsune_shaders/mesh_fragment.spv.hpp>
#include <hatsune_shaders/mesh_only.spv.hpp>
#include <hatsune_shaders/mesh_task.spv.hpp>
#include <hatsune_shaders/task.spv.hpp>
#else
#include <hatsune/utils/pipeline_manager.hpp>
#endif

#include <algorithm>
#include <array>
#include <iostream>

namespace hs = hatsune;

auto main() -> int
{
    auto instance = hs::create_instance({.app_name = "Mesh shader objects"});
    auto const selected = instance.try_choose_device(hs::ImplicitFeatureFlagBits::MESH_SHADER);
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    constexpr auto format = hs::Format::R32_UINT;
#ifdef HATSUNE_OFFLINE
    auto const mesh = device.create_raster_pipeline({
        .mesh_shader_info = hs::shaders::mesh_only::shader_info(),
        .fragment_shader_info = hs::shaders::mesh_fragment::shader_info(),
        .color_attachments = {{.format = format}}, .push_data_size = 0,
    });
    auto const task = device.create_raster_pipeline({
        .mesh_shader_info = hs::shaders::mesh_task::shader_info(),
        .fragment_shader_info = hs::shaders::mesh_fragment::shader_info(),
        .task_shader_info = hs::shaders::task::shader_info(),
        .color_attachments = {{.format = format}}, .push_data_size = 0,
    });
#else
    auto manager = hs::PipelineManager({.device = device, .root_paths = {HATSUNE_SAMPLE_PATH}});
    auto stage = [](char const * entry, bool with_task) {
        return hs::ShaderCompileInfo{
            .source = hs::ShaderFile{"mesh.slang"}, .entry_point = entry,
            .defines = {{"WITH_TASK", with_task ? "1" : "0"}}, .expected_push_layout = "",
        };
    };
    auto const direct = manager.add_raster_pipeline({
        .mesh_shader_info = stage("emitTriangle", false), .fragment_shader_info = stage("shade", false),
        .color_attachments = {{.format = format}}, .push_data_size = 0,
    });
    auto const amplified = manager.add_raster_pipeline({
        .mesh_shader_info = stage("emitTriangle", true), .fragment_shader_info = stage("shade", false),
        .task_shader_info = stage("launch", true), .color_attachments = {{.format = format}}, .push_data_size = 0,
    });
    if (!direct || !amplified)
    {
        std::cerr << direct.message() << amplified.message() << '\n';
        return 1;
    }
    auto const & mesh = *direct.value();
    auto const & task = *amplified.value();
#endif
    auto const color = device.create_image({
        .format = format, .size = {3, 1, 1},
        .usage = hs::ImageUsageFlagBits::COLOR_ATTACHMENT | hs::ImageUsageFlagBits::TRANSFER_SRC,
    });
    auto const readback = device.create_buffer({.size = 3 * sizeof(hs::u32), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
    // Dispatch dimensions followed by the draw count, in the same indirect buffer.
    constexpr std::array arguments{1u, 1u, 1u, 1u};
    auto const indirect = device.create_buffer({.size = sizeof(arguments), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE});
    std::ranges::copy(arguments, device.buffer_host_address_as<hs::u32>(indirect).value());
    auto recorder = device.create_command_recorder({});
    recorder.pipeline_image_barrier({.dst_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE, .image = color,
                                     .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
    auto render = std::move(recorder).begin_renderpass({
        .color_attachments = {{.image_view = color.default_view(), .load_op = hs::AttachmentLoadOp::CLEAR,
                               .clear_value = std::array<hs::u32, 4>{}}},
        .render_area = {.width = 3, .height = 1},
    });
    // One pixel per draw. Rebinding the direct mesh must also unbind the task shader.
    for (int x = 0; x < 3; ++x)
    {
        render.set_pipeline(x == 1 ? task : mesh);
        render.set_scissor({.x = x, .width = 1, .height = 1});
        if (x == 0)
            render.draw_mesh_tasks({.x = 1, .y = 1, .z = 1});
        else if (x == 1)
            render.draw_mesh_tasks_indirect({.indirect_buffer = indirect});
        else
            render.draw_mesh_tasks_indirect_count({.indirect_buffer = indirect, .count_buffer = indirect, .count_offset = 12, .max_count = 1});
    }
    recorder = std::move(render).end_renderpass();
    recorder.pipeline_barrier({.src_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE, .dst_access = hs::AccessConsts::TRANSFER_READ});
    recorder.copy_image_to_buffer({.src_image = color, .image_extent = {3, 1, 1}, .dst_buffer = readback});
    recorder.pipeline_barrier({.src_access = hs::AccessConsts::TRANSFER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
    auto const index = device.submit_commands({.command_lists = std::array{recorder.complete_current_commands()}});
    if (!device.wait_on_submit({.queue_submit_index = index}))
        return 1;
    auto const * pixels = device.buffer_host_address_as<hs::u32>(readback).value();
    std::cout << device.properties().device_name << ": mesh / task+mesh / mesh = "
              << pixels[0] << ", " << pixels[1] << ", " << pixels[2] << '\n';
    bool const passed = pixels[0] == 39 && pixels[1] == 46 && pixels[2] == 39;
    device.destroy_buffer(indirect);
    device.destroy_buffer(readback);
    device.destroy_image(color);
    device.collect_garbage();
    return passed ? 0 : 1;
}
