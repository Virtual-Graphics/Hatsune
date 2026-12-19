#include <hatsune/hatsune.hpp>
#include <hatsune/utils/pipeline_manager.hpp>

#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>

namespace hs = hatsune;
using namespace std::chrono_literals;

// All variants have identical size, even though the host contract changes.
constexpr auto baseline = "uint a; uint b; column_major float2x3 m; uint weights[2];";
static void write_shader(char const * path, char const * fields, char const * marker, char const * resource = "BufferId", char const * group = "1,1,1")
{
    auto file = std::ofstream{path};
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << "#include <hatsune/hatsune.slang>\n"
         << "struct Inner { " << fields << " hatsune::" << resource << " resource; };\n"
         << "struct Data { uint* output; Inner payload; };\n"
         << "[[vk::push_constant]] ConstantBuffer<Data> params;\n"
         << "[shader(\"compute\")] [numthreads(" << group << ")] void probe(uint3 id : SV_DispatchThreadID) { if (all(id == 0)) params.output[0] = " << marker << "; }\n"
         << "[shader(\"fragment\")] float4 color() : SV_Target { return float4(0, 0, 0, 1); }\n";
    file.close();
}

static auto incompatible(hs::PipelineReloadResult const & result, std::string_view stage) -> bool
{
    if (auto const * error = std::get_if<hs::PipelineReloadError>(&result))
    {
        std::cout << error->message << '\n';
        return error->message.contains("incompatible Slang push-data layout") && error->message.contains(stage);
    }
    std::cerr << "Expected layout rejection for " << stage << '\n';
    return false;
}

auto main() -> int
{
    auto instance = hs::create_instance({});
    auto const selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    constexpr auto compute_file = HATSUNE_TEST_DIR "/compute.slang";
    constexpr auto fragment_file = HATSUNE_TEST_DIR "/fragment.slang";
    auto config = hs::PipelineManagerInfo{
        .device = device,
        .root_paths = {HATSUNE_SHADER_INCLUDE_DIR},
        .spirv_cache_folder = HATSUNE_TEST_DIR "/cache",
        .register_null_pipelines_when_first_compile_fails = true,
    };
    auto manager = hs::PipelineManager(config);
    auto info = hs::ComputePipelineCompileInfo{.source = hs::ShaderFile{compute_file}, .entry_point = "probe", .push_data_size = 56};
    write_shader(compute_file, baseline, "missing_symbol");
    auto result = manager.add_compute_pipeline(info);
    if (!result || result.value()->is_valid())
        return 1;
    std::this_thread::sleep_for(260ms);
    write_shader(compute_file, baseline, "39");
    if (!std::holds_alternative<hs::PipelineReloadSuccess>(manager.reload_all()) || !result.value()->is_valid())
        return 1;

    auto const & pipeline = *result.value();
    auto const original = pipeline;
    auto const output = device.create_buffer({.size = sizeof(hs::u32), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
    auto dispatch = [&]()
    {
        auto recorder = device.create_command_recorder({});
        recorder.set_pipeline(pipeline);
        recorder.push_data(device.device_address(output).value()); // Only the first field is used.
        recorder.dispatch({1, 1, 1});
        recorder.pipeline_barrier({.src_access = hs::AccessConsts::COMPUTE_SHADER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
        auto const index = device.submit_commands({.command_lists = std::array{recorder.complete_current_commands()}});
        device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
        return *device.buffer_host_address_as<hs::u32>(output).value();
    };
    bool passed = dispatch() == 39;
    for (auto fields : {"float a; uint b; column_major float2x3 m; uint weights[2];",
                        "uint b; uint a; column_major float2x3 m; uint weights[2];",
                        "uint a; uint b; row_major float2x3 m; uint weights[2];",
                        "uint a; uint b; column_major float2x3 m; uint2 weights;"})
    {
        std::this_thread::sleep_for(260ms);
        write_shader(compute_file, fields, "7");
        passed &= incompatible(manager.reload_all(), "COMP probe") && pipeline.get() == original.get() && dispatch() == 39;
    }

    std::this_thread::sleep_for(260ms);
    write_shader(compute_file, baseline, "7", "SamplerId");
    passed &= incompatible(manager.reload_all(), "Params.payload.resource") && pipeline.get() == original.get() && dispatch() == 39;

    bool cached = false;
    auto parallel = hs::PipelineManagerParallelInfo{
        .blocking_parallel_for = [](void *, hs::u32 count, void * data, void (*run)(void *, hs::u32, hs::u32))
        {
            std::vector<std::jthread> workers;
            for (hs::u32 i = 0; i < count; ++i)
                workers.emplace_back(run, data, i, i);
        },
        .worker_thread_count = 2,
        .print_user_data = &cached,
        .print_fn = [](void * data, char const * message, hs::u32, hs::u32, hs::u32)
        {
            if (std::string_view{message}.contains("CACHED"))
                *static_cast<bool *>(data) = true;
        },
    };
    // Warm just the replacement, so reload cannot depend on live Slang objects.
    std::this_thread::sleep_for(260ms);
    write_shader(compute_file, "uint a; uint b; column_major float3x2 m; uint weights[2];", "7");
    auto warm = hs::PipelineManager(config).add_compute_pipeline(info);
    passed &= warm && warm.value()->is_valid() && incompatible(manager.reload_all_parallel(parallel), "COMP probe") && cached && dispatch() == 39;

    // No explicit host dimensions: the first successful compile (after a null pipeline)
    // supplies the baseline. Both a fresh and a cached replacement must preserve it.
    auto reject_group = [&](hs::PipelineReloadResult const & reload, std::string_view dimensions)
    {
        auto const * error = std::get_if<hs::PipelineReloadError>(&reload);
        if (error)
            std::cout << error->message << '\n';
        return error && error->message.contains("COMP probe") && error->message.contains("thread group size") &&
               error->message.contains("1x1x1") && error->message.contains(dimensions) &&
               pipeline.get() == original.get() && dispatch() == 39;
    };
    std::this_thread::sleep_for(260ms);
    write_shader(compute_file, baseline, "7", "BufferId", "4,2,1");
    passed &= reject_group(manager.reload_all(), "4x2x1");
    std::this_thread::sleep_for(260ms);
    write_shader(compute_file, baseline, "7", "BufferId", "1,1,2");
    auto warm_group = hs::PipelineManager(config).add_compute_pipeline(info);
    cached = false;
    passed &= warm_group && warm_group.value()->is_valid() && reject_group(manager.reload_all_parallel(parallel), "1x1x2") && cached;

    // A failed fragment stage must not block a compatible compute replacement.
    write_shader(fragment_file, baseline, "39");
    auto raster = manager.add_raster_pipeline({
        .vertex_shader_info = hs::ShaderCompileInfo{.source = hs::ShaderCode{R"([shader("vertex")] float4 pos() : SV_Position { return float4(0,0,0,1); })"}, .entry_point = "pos"},
        .fragment_shader_info = hs::ShaderCompileInfo{.source = hs::ShaderFile{fragment_file}, .entry_point = "color"},
        .color_attachments = {{.format = hs::Format::R8G8B8A8_UNORM}},
        .push_data_size = 56,
    });
    if (raster && raster.value()->is_valid())
    {
        auto const previous = *raster.value();
        std::this_thread::sleep_for(260ms);
        write_shader(compute_file, baseline, "7");
        write_shader(fragment_file, "uint a; uint b; row_major float2x3 m; uint weights[2];", "39");
        passed &= incompatible(manager.reload_all_parallel(parallel), "FRAG color") && raster.value()->get() == previous.get() && dispatch() == 7;
    }
    else
    {
        std::cerr << raster.message() << '\n';
        passed = false;
    }
    device.destroy_buffer(output);
    device.collect_garbage();
    return passed ? 0 : 1;
}
