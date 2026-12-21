#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/probe.spv.hpp>
#include <hatsune_shaders/shared_records.hpp>
#ifdef WITH_MANAGER
#include <hatsune/utils/pipeline_manager.hpp>
#endif
#ifdef WITH_GRAPH
#include <hatsune/utils/task_graph.hpp>
#endif

#include <array>
#include <iostream>

#if defined(VULKAN_H_) || defined(GLFW_VERSION_MAJOR) || defined(HATSUNE_BUILT_WITH_X11) || defined(HATSUNE_BUILT_WITH_WAYLAND)
#error Private backend dependencies leaked to the consumer
#endif

namespace hs = hatsune;
namespace probe = hs::shaders::probe;
static_assert(sizeof(hs::shaders::shared_records::ConsumerRecord) == 39 * sizeof(hs::u32));

auto main() -> int
{
    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
#ifdef WITH_GRAPH
    auto graph = hs::TaskGraph({.device = device});
#endif
    auto dispatch = [&](hs::ComputePipeline const & pipeline)
    {
        auto output = device.create_buffer({.size = 4, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
        auto data = device.buffer_host_address_as<hs::u32>(output).value();
        *data = 0;
        auto commands = device.create_command_recorder({});
        commands.set_pipeline(pipeline);
        commands.push_data(probe::Params{.destination = output});
        commands.dispatch({1, 1, 1});
        commands.pipeline_barrier({.src_access = hs::AccessConsts::COMPUTE_SHADER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
        auto index = device.submit_commands({.command_lists = std::array{commands.complete_current_commands()}});
        device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
        auto value = *data;
        device.destroy_buffer(output);
        device.collect_garbage();
        std::cout << "Expected 39, got " << value << '\n';
        return value == 39;
    };
    if (!dispatch(device.create_compute_pipeline({.shader_info = probe::shader_info(), .push_data_size = probe::push_data_size})))
        return 1;
#ifdef WITH_MANAGER
    auto manager = hs::PipelineManager({.device = device, .root_paths = {SHADER_DIR, SHADER_DIR "/include", HATSUNE_SHADER_INCLUDE_DIR}});
    auto runtime = manager.add_compute_pipeline({
        .source = hs::ShaderFile{"probe.slang"},
        .entry_point = probe::source_entry,
        .defines = {{"OFFSET", "7"}},
        .expected_push_layout = probe::push_layout,
        .expected_thread_group_size = probe::thread_group_size,
        .push_data_size = probe::push_data_size,
    });
    if (!runtime)
    {
        std::cerr << runtime.message() << '\n';
        return 1;
    }
    if (!dispatch(*runtime.value()))
        return 1;
#endif
}
