#ifdef HATSUNE_OFFLINE
#include <hatsune_shaders/inspect_layout.spv.hpp>
#else
#include <hatsune/utils/pipeline_manager.hpp>
#include <hatsune_shaders/inspect_layout.hpp>
#endif

#include <algorithm>
#include <iostream>

namespace hs = hatsune;
namespace shader = hs::shaders::inspect_layout;
static_assert(std::is_same_v<decltype(shader::Item::buffer), hs::BufferId>);
static_assert(std::is_same_v<decltype(shader::Transform::rows), hs::ShaderMatrix<float, 3, 2, hs::MatrixLayout::ROW_MAJOR>>);
static_assert(std::is_same_v<decltype(shader::Transform::implicitOrder), hs::ShaderMatrix<float, 2, 3, hs::MatrixLayout::COLUMN_MAJOR>>);
static_assert(sizeof(shader::Item) == 16 && offsetof(shader::Params, items) == 128);
static_assert(shader::reflected_size == 156 && shader::push_data_size == 160);

auto main() -> int
{
    auto instance = hs::create_instance({});
    auto const selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
#ifdef HATSUNE_OFFLINE
    auto pipeline = device.create_compute_pipeline({.shader_info = shader::shader_info(), .push_data_size = shader::push_data_size});
#else
    auto manager = hs::PipelineManager({.device = device, .root_paths = {HATSUNE_SAMPLE_PATH, HATSUNE_SHADER_INCLUDE_DIR}, .spirv_cache_folder = "layout-cache"});
    auto info = hs::ComputePipelineCompileInfo{
        .source = hs::ShaderFile{"layout.slang"},
        .entry_point = shader::source_entry,
        .expected_push_layout = shader::push_layout,
        .expected_thread_group_size = shader::thread_group_size,
        .push_data_size = shader::push_data_size,
    };
    auto expect_mismatch = [&](std::string_view field) {
        auto rejected = manager.add_compute_pipeline(info);
        if (rejected.is_err() && rejected.message().contains("incompatible Slang push-data layout") && rejected.message().contains(field))
            return true;
        std::cerr << "Expected layout mismatch at " << field << ": " << rejected.message() << '\n';
        return false;
    };
    // Same byte count as the generated header, but different matrix storage.
    info.defines = {{"CHANGE_STORAGE", "1"}};
    if (!expect_mismatch("Params.transform.rows@32"))
        return 1;
    info.defines.clear();
    auto result = manager.add_compute_pipeline(info);
    if (result.is_err())
    {
        std::cerr << result.message() << '\n';
        return 1;
    }
    // The same compiled stage is now cached. Simulate a stale host header.
    info.expected_thread_group_size = std::array{1u, 1u, 2u};
    auto bad_group = manager.add_compute_pipeline(info);
    if (!bad_group.is_err() || !bad_group.message().contains("expected 1x1x2, got 1x1x1"))
        return 1;
    info.expected_thread_group_size = shader::thread_group_size;
    auto & expected_layout = *info.expected_push_layout;
    expected_layout.replace(expected_layout.find("hatsune.BufferId"), sizeof("hatsune.BufferId") - 1, "hatsune.SamplerId");
    if (!expect_mismatch("Params.items[].buffer@128"))
        return 1;
    auto const & pipeline = *result.value();
#endif
    constexpr std::array expected{11u, 17u, 23u, 39u, 46u};
    auto const output = device.create_buffer({.size = sizeof(expected), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
    auto params = shader::Params{.output = device.device_address(output).value()};
    params.transform.implicitOrder(0, 2) = 11;
    params.transform.rows(2, 0) = 17;
    params.transform.columns[1](1, 0) = 23;
    params.offsets[1][1] = 32;
    params.items[0].bias = 7;
    params.items[1] = {.buffer = output, .bias = 46};

    auto recorder = device.create_command_recorder({});
    recorder.set_pipeline(pipeline);
    recorder.push_data(params);
    recorder.dispatch({1, 1, 1});
    recorder.pipeline_barrier({.src_access = hs::AccessConsts::COMPUTE_SHADER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
    auto const index = device.submit_commands({.command_lists = std::array{recorder.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
    auto const * values = device.buffer_host_address_as<hs::u32>(output).value();
    for (auto value : std::span{values, expected.size()})
        std::cout << value << ' ';
    std::cout << '\n';
    bool const passed = std::equal(expected.begin(), expected.end(), values);
    device.destroy_buffer(output);
    device.collect_garbage();
    return passed ? 0 : 1;
}
