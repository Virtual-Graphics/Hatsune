#include <hatsune/utils/pipeline_manager.hpp>
#include <hatsune_shaders/reload_marker.hpp>

#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>

namespace hs = hatsune;
using Params = hs::shaders::reload_marker::Params;

// Edit a translation unit in the build directory, never the checked-in shader.
static void write_shader(char const * marker, char const * element = "uint")
{
    auto file = std::ofstream{HATSUNE_RELOAD_PATH};
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << "#define ELEMENT " << element << "\n#define MARKER " << marker << "\n#include \"marker.slang\"\n";
    file.close();
}

auto main() -> int
{
    using namespace std::chrono_literals;
    auto instance = hs::create_instance({});
    auto const selected = instance.try_choose_device(hs::ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE);
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    auto manager = hs::PipelineManager({.device = device, .root_paths = {HATSUNE_SAMPLE_PATH}});
    write_shader("39");
    auto result = manager.add_ray_tracing_pipeline({
        .ray_gen_infos = {{.source = hs::ShaderFile{HATSUNE_RELOAD_PATH}, .entry_point = "raygen", .expected_push_layout = hs::shaders::reload_marker::push_layout}},
        .shader_groups_infos = {{.type = hs::ShaderGroup::GENERAL, .general_shader_index = 0}},
        .max_ray_recursion_depth = 1,
        .push_data_size = sizeof(Params),
    });
    if (result.is_err())
    {
        std::cerr << result.message() << '\n';
        return 1;
    }
    auto const & pipeline = *result.value();
    auto sbt = pipeline.create_default_sbt();
    auto const output = device.create_buffer({.size = sizeof(hs::u32), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
    auto trace = [&]()
    {
        auto recorder = device.create_command_recorder({});
        recorder.set_pipeline(pipeline);
        recorder.push_data(Params{.output = device.device_address(output).value()});
        recorder.trace_rays({.shader_binding_table = sbt.table});
        recorder.pipeline_barrier({.src_access = hs::AccessConsts::RAY_TRACING_SHADER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
        auto const index = device.submit_commands({.command_lists = std::array{recorder.complete_current_commands()}});
        device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
        auto const value = *device.buffer_host_address_as<hs::u32>(output).value();
        std::cout << "RayGen marker=" << value << '\n';
        return value;
    };
    bool passed = pipeline.is_sbt_current(sbt.table) && trace() == 39;

    // The manager throttles filesystem scans to one per 250 ms.
    std::this_thread::sleep_for(260ms);
    write_shader("missing_symbol");
    auto const failed = manager.reload_all();
    passed &= std::holds_alternative<hs::PipelineReloadError>(failed) && pipeline.is_sbt_current(sbt.table) && trace() == 39;

    std::this_thread::sleep_for(260ms);
    write_shader("7", "int"); // Same address size, incompatible pointer target.
    auto const incompatible = manager.reload_all();
    auto const * mismatch = std::get_if<hs::PipelineReloadError>(&incompatible);
    passed &= mismatch && mismatch->message.contains("incompatible Slang push-data layout") && pipeline.is_sbt_current(sbt.table) && trace() == 39;

    std::this_thread::sleep_for(260ms);
    write_shader("7");
    auto const reloaded = manager.reload_all();
    if (auto const * error = std::get_if<hs::PipelineReloadError>(&reloaded))
        std::cerr << error->message << '\n';
    passed &= std::holds_alternative<hs::PipelineReloadSuccess>(reloaded) && !pipeline.is_sbt_current(sbt.table);
    if (!pipeline.is_sbt_current(sbt.table))
    {
        auto const previous = sbt.buffer;
        sbt = pipeline.create_default_sbt();
        device.destroy_buffer(previous);
    }
    passed &= pipeline.is_sbt_current(sbt.table) && trace() == 7;
    device.destroy_buffer(sbt.buffer);
    device.destroy_buffer(output);
    device.collect_garbage();
    return passed ? 0 : 1;
}
