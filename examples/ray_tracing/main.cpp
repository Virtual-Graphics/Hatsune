#include <hatsune/hatsune.hpp>
#include <hatsune/utils/pipeline_manager.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <string_view>

namespace hs = hatsune;

struct Params
{
    hs::TlasId tlas;
    hs::DeviceAddress results;
};

// Two parallel rays: one through the center of the triangle, one outside it.
auto main(int argc, char ** argv) -> int
{
    bool const query = argc == 2 && std::string_view{argv[1]} == "--query";
    if (argc > 1 && !query)
    {
        std::cerr << "Usage: hatsune_ray_tracing [--query]\n";
        return 1;
    }
    auto instance = hs::create_instance({});
    auto const feature = query ? hs::ImplicitFeatureFlagBits::RAY_QUERY : hs::ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE;
    auto const selected = instance.try_choose_device(feature);
    if (!selected)
    {
        std::cout << "No compatible Vulkan 1.4 device for " << (query ? "ray query" : "ray tracing pipeline") << '\n';
        return 77;
    }
    auto device = instance.create_device(*selected);
    std::cout << "Device: " << device.properties().device_name << std::endl;
    auto manager = hs::PipelineManager({.device = device, .root_paths = {HATSUNE_SAMPLE_PATH}});
    auto const source = hs::ShaderFile{"triangle.slang"};
    std::shared_ptr<hs::ComputePipeline> compute;
    std::shared_ptr<hs::RayTracingPipeline> pipeline;
    hs::RayTracingPipeline::SbtPair sbt = {};
    if (query)
    {
        auto result = manager.add_compute_pipeline({
            .source = source,
            .entry_point = "query",
            .push_constant_size = sizeof(Params),
        });
        if (result.is_err())
        {
            std::cerr << result.message() << '\n';
            return 1;
        }
        compute = result.value();
    }
    else
    {
        // Declare groups in stage order; the default SBT packs miss before hit.
        auto result = manager.add_ray_tracing_pipeline({
            .ray_gen_infos = {{.source = source, .entry_point = "raygen"}},
            .closest_hit_infos = {{.source = source, .entry_point = "closestHit"}},
            .miss_hit_infos = {{.source = source, .entry_point = "miss"}},
            .shader_groups_infos = {
                {.type = hs::ShaderGroup::GENERAL, .general_shader_index = 0},
                {.type = hs::ShaderGroup::TRIANGLES_HIT_GROUP, .closest_hit_shader_index = 1},
                {.type = hs::ShaderGroup::GENERAL, .general_shader_index = 2},
            },
            .max_ray_recursion_depth = 1,
            .push_constant_size = sizeof(Params),
            .name = "triangle",
        });
        if (result.is_err())
        {
            std::cerr << result.message() << '\n';
            return 1;
        }
        pipeline = result.value();
        sbt = pipeline->create_default_sbt();
    }

    auto upload = [&](auto const & data, char const * name)
    {
        auto buffer = device.create_buffer({
            .size = sizeof(data),
            .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE,
            .name = name,
        });
        std::memcpy(device.buffer_host_address(buffer).value(), &data, sizeof(data));
        return buffer;
    };
    auto vertices = upload(std::array{-1.f, -1.f, 0.f, 1.f, -1.f, 0.f, 0.f, 1.f, 0.f}, "vertices");
    auto triangles = std::array{hs::BlasTriangleGeometryInfo{
        .vertex_data = device.device_address(vertices).value(),
        .max_vertex = 2,
        .index_type = hs::IndexType::none,
        .count = 1,
    }};
    auto blas_build = hs::BlasBuildInfo{.geometries = hs::Span<hs::BlasTriangleGeometryInfo const>{triangles}};
    auto const blas_sizes = device.blas_build_sizes(blas_build);
    blas_build.dst_blas = device.create_blas({.size = blas_sizes.acceleration_structure_size, .name = "triangle"});

    auto instances = upload(hs::BlasInstanceData{
                                .blas_device_address = device.device_address(blas_build.dst_blas).value(),
                            },
                            "instances");
    auto descriptions = std::array{hs::TlasInstanceInfo{.data = device.device_address(instances).value(), .count = 1}};
    auto tlas_build = hs::TlasBuildInfo{.instances = descriptions};
    auto const tlas_sizes = device.tlas_build_sizes(tlas_build);
    tlas_build.dst_tlas = device.create_tlas({.size = tlas_sizes.acceleration_structure_size, .name = "scene"});

    // The BLAS -> TLAS barrier also allows the two builds to share scratch storage.
    hs::u64 const alignment = device.properties().acceleration_structure_properties.value().min_acceleration_structure_scratch_offset_alignment;
    auto scratch = device.create_buffer({
        .size = std::max(blas_sizes.build_scratch_size, tlas_sizes.build_scratch_size) + alignment - 1,
        .name = "AS scratch",
    });
    blas_build.scratch_data = (device.device_address(scratch).value() + alignment - 1) & ~(alignment - 1);
    tlas_build.scratch_data = blas_build.scratch_data;
    auto readback = device.create_buffer({
        .size = 2 * sizeof(hs::u32),
        .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM,
        .name = "hit and miss",
    });
    auto const params = Params{tlas_build.dst_tlas, device.device_address(readback).value()};
    auto recorder = device.create_command_recorder({});
    recorder.build_acceleration_structures({.blas_build_infos = std::array{blas_build}});
    recorder.pipeline_barrier({
        .src_access = hs::AccessConsts::ACCELERATION_STRUCTURE_BUILD_READ_WRITE,
        .dst_access = hs::AccessConsts::ACCELERATION_STRUCTURE_BUILD_READ_WRITE,
    });
    recorder.build_acceleration_structures({.tlas_build_infos = std::array{tlas_build}});
    recorder.pipeline_barrier({
        .src_access = hs::AccessConsts::ACCELERATION_STRUCTURE_BUILD_WRITE,
        .dst_access = query ? hs::AccessConsts::COMPUTE_SHADER_READ : hs::AccessConsts::RAY_TRACING_SHADER_READ,
    });
    if (query)
    {
        recorder.set_pipeline(*compute);
        recorder.push_constant(params);
        recorder.dispatch({1, 1, 1});
    }
    else
    {
        recorder.set_pipeline(*pipeline);
        recorder.push_constant(params);
        recorder.trace_rays({.width = 2, .shader_binding_table = sbt.table});
    }
    recorder.pipeline_barrier({
        .src_access = query ? hs::AccessConsts::COMPUTE_SHADER_WRITE : hs::AccessConsts::RAY_TRACING_SHADER_WRITE,
        .dst_access = hs::AccessConsts::HOST_READ,
    });
    device.submit_commands({.command_lists = std::array{recorder.complete_current_commands()}});
    device.wait_idle();

    auto const * values = device.buffer_host_address_as<hs::u32>(readback).value();
    std::cout << (query ? "RayQuery" : "TraceRays") << ": hit=" << values[0] << " miss=" << values[1] << '\n';
    bool const passed = values[0] == 39 && values[1] == 7;
    if (pipeline)
        device.destroy_buffer(sbt.buffer);
    device.destroy_buffer(readback);
    device.destroy_buffer(scratch);
    device.destroy_tlas(tlas_build.dst_tlas);
    device.destroy_buffer(instances);
    device.destroy_blas(blas_build.dst_blas);
    device.destroy_buffer(vertices);
    device.collect_garbage();
    return passed ? 0 : 1;
}
