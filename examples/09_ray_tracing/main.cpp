#include "triangle.hpp"

#ifdef HATSUNE_OFFLINE
#include <hatsune_shaders/triangle_raygen.spv.hpp>
#include <hatsune_shaders/triangle_miss.spv.hpp>
#include <hatsune_shaders/triangle_hit.spv.hpp>
#include <hatsune_shaders/triangle_second_hit.spv.hpp>
#include <hatsune_shaders/triangle_query.spv.hpp>
#else
#include <hatsune/utils/pipeline_manager.hpp>
#include <hatsune_shaders/triangle_query.hpp>
#endif

#include <algorithm>
#include <cstring>
#include <iostream>
#include <string_view>

static auto upload(hs::Device & device, auto const & data, char const * name) -> hs::BufferId
{
    auto buffer = device.create_buffer({
        .size = sizeof(data),
        .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE,
        .name = name,
    });
    std::memcpy(device.buffer_host_address(buffer).value(), &data, sizeof(data));
    return buffer;
}

auto upload_triangle(hs::Device & device, float x_offset) -> hs::BufferId
{
    return upload(device, std::array{x_offset - 1.f, -1.f, 0.f, x_offset + 1.f, -1.f, 0.f, x_offset, 1.f, 0.f}, "vertices");
}

void Triangle::trace(hs::CommandRecorder & recorder, Params params, hs::DeviceAddress indirect) const
{
    if (compute)
    {
        recorder.set_pipeline(*compute);
        recorder.push_data(params);
        recorder.dispatch({1, 1, 1});
    }
    else
    {
        recorder.set_pipeline(*pipeline);
        recorder.push_data(params);
        if (indirect)
            recorder.trace_rays_indirect({.indirect_device_address = indirect, .shader_binding_table = sbt.table});
        else
            recorder.trace_rays({.width = width(), .shader_binding_table = sbt.table});
    }
}

auto Triangle::check(hs::Device & device, bool shifted) const -> bool
{
    auto const * values = device.buffer_host_address_as<hs::u32>(readback).value();
    std::cout << (compute ? "RayQuery" : indirect_args.is_empty() ? "TraceRays" : "TraceRaysIndirect");
    if (instance_count == 2)
    {
        std::cout << (shifted ? " replay: " : ": ") << values[0] << ", " << values[1] << ", " << values[2] << '\n';
        auto const expected = shifted ? std::array{7u, 39u, 23u} : std::array{39u, 23u, 7u};
        return std::equal(expected.begin(), expected.end(), values);
    }
    if (shifted)
        std::cout << " replay: miss=" << values[0] << " hit=" << values[1] << '\n';
    else
        std::cout << ": hit=" << values[0] << " miss=" << values[1] << '\n';
    return values[shifted ? 1 : 0] == 39 && values[shifted ? 0 : 1] == 7;
}

static auto run_explicit(hs::Device & device, Triangle const & scene) -> bool
{
    auto const blas = device.create_blas({.size = scene.blas_size, .name = "triangle"});
    auto const tlas = device.create_tlas({.size = scene.tlas_size, .name = "scene"});
    auto const instances = upload(device, scene.instances(device.device_address(blas).value()), "instances");
    auto const scratch = device.create_buffer({.size = scene.scratch_size, .name = "AS scratch"});
    auto const address = scene.aligned_scratch(device.device_address(scratch).value());
    auto const triangles = triangle_geometry(device.device_address(scene.vertices).value());
    auto const descriptions = std::array{hs::TlasInstanceInfo{.data = device.device_address(instances).value(), .count = scene.instance_count}};
    auto const blas_build = hs::BlasBuildInfo{
        .dst_blas = blas,
        .geometries = std::span<hs::BlasTriangleGeometryInfo const>{triangles},
        .scratch_data = address,
    };
    auto const tlas_build = hs::TlasBuildInfo{.dst_tlas = tlas, .instances = descriptions, .scratch_data = address};
    auto recorder = device.create_command_recorder({});
    recorder.build_acceleration_structures({.blas_build_infos = std::array{blas_build}});
    recorder.pipeline_barrier({
        .src_access = hs::AccessConsts::ACCELERATION_STRUCTURE_BUILD_READ_WRITE,
        .dst_access = hs::AccessConsts::ACCELERATION_STRUCTURE_BUILD_READ_WRITE,
    });
    recorder.build_acceleration_structures({.tlas_build_infos = std::array{tlas_build}});
    recorder.pipeline_barrier({
        .src_access = hs::AccessConsts::ACCELERATION_STRUCTURE_BUILD_WRITE,
        .dst_access = scene.compute ? hs::AccessConsts::COMPUTE_SHADER_READ : hs::AccessConsts::RAY_TRACING_SHADER_READ,
    });
    auto const indirect = scene.indirect_args.is_empty() ? 0 : device.device_address(scene.indirect_args).value();
    scene.trace(recorder, {tlas, device.device_address(scene.readback).value()}, indirect);
    recorder.pipeline_barrier({
        .src_access = scene.compute ? hs::AccessConsts::COMPUTE_SHADER_WRITE : hs::AccessConsts::RAY_TRACING_SHADER_WRITE,
        .dst_access = hs::AccessConsts::HOST_READ,
    });
    auto const submission = device.submit_commands({.command_lists = std::array{recorder.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = submission});
    device.destroy_buffer(scratch);
    device.destroy_tlas(tlas);
    device.destroy_buffer(instances);
    device.destroy_blas(blas);
    return scene.check(device);
}

// Rays pass through x = 0, 2, ... . Replaying moves all instances one ray to the right.
auto main(int argc, char ** argv) -> int
{
    bool query = false;
    bool materials = false;
    bool indirect = false;
    bool graph = false;
    bool persistent = false;
    for (int i = 1; i < argc; ++i)
    {
        auto const arg = std::string_view{argv[i]};
        if (arg == "--query")
            query = true;
        else if (arg == "--materials")
            materials = true;
        else if (arg == "--indirect")
            indirect = true;
        else if (arg == "--graph")
            graph = true;
        else if (arg == "--persistent")
            persistent = true;
        else
        {
            std::cerr << "Usage: hatsune_ray_tracing [--query | [--materials] [--indirect]] [--graph [--persistent]]\n";
            return 1;
        }
    }
    if (query && (materials || indirect))
    {
        std::cerr << "--materials and --indirect require the ray tracing pipeline\n";
        return 1;
    }
    if (persistent && !graph)
    {
        std::cerr << "--persistent requires --graph\n";
        return 1;
    }
#ifndef HATSUNE_SAMPLE_TASK_GRAPH
    if (graph)
    {
        std::cerr << "--graph requires HATSUNE_BUILD_TASK_GRAPH=ON\n";
        return 1;
    }
#endif
    auto instance = hs::create_instance({});
    auto feature = query ? hs::ImplicitFeatureFlagBits::RAY_QUERY : hs::ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE;
    if (indirect)
        feature = feature | hs::ImplicitFeatureFlagBits::TRACE_RAYS_INDIRECT;
    auto const selected = instance.try_choose_device(feature);
    if (!selected)
    {
        std::cout << "No compatible Vulkan 1.4 device for " << (query ? "ray query" : "ray tracing pipeline") << '\n';
        return 77;
    }
    auto device = instance.create_device(*selected);
    std::cout << "Device: " << device.properties().device_name << std::endl;
    std::shared_ptr<hs::ComputePipeline> compute;
    std::shared_ptr<hs::RayTracingPipeline> pipeline;
    hs::RayTracingPipeline::SbtPair sbt = {};
    // The default SBT packs miss before hit, regardless of declaration order.
    constexpr std::array groups{
        hs::RayTracingShaderGroupInfo{.type = hs::ShaderGroup::GENERAL, .general_shader_index = 0},
        hs::RayTracingShaderGroupInfo{.type = hs::ShaderGroup::TRIANGLES_HIT_GROUP, .closest_hit_shader_index = 1},
        hs::RayTracingShaderGroupInfo{.type = hs::ShaderGroup::GENERAL, .general_shader_index = 3},
        hs::RayTracingShaderGroupInfo{.type = hs::ShaderGroup::TRIANGLES_HIT_GROUP, .closest_hit_shader_index = 2},
    };
#ifdef HATSUNE_OFFLINE
    if (query)
    {
        compute = std::make_shared<hs::ComputePipeline>(device.create_compute_pipeline({
            .shader_info = hs::shaders::triangle_query::shader_info(),
            .push_data_size = sizeof(Params),
        }));
    }
    else
    {
        pipeline = std::make_shared<hs::RayTracingPipeline>(device.create_ray_tracing_pipeline({
            .ray_gen_shaders = std::array{hs::shaders::triangle_raygen::shader_info()},
            .closest_hit_shaders = std::array{hs::shaders::triangle_hit::shader_info(), hs::shaders::triangle_second_hit::shader_info()},
            .miss_hit_shaders = std::array{hs::shaders::triangle_miss::shader_info()},
            .shader_groups = groups,
            .max_ray_recursion_depth = 1,
            .push_data_size = sizeof(Params),
            .name = "triangle",
        }));
    }
#else
    auto manager = hs::PipelineManager({.device = device, .root_paths = {HATSUNE_SAMPLE_PATH, HATSUNE_SHADER_INCLUDE_DIR}});
    auto const source = hs::ShaderFile{"triangle.slang"};
    auto const stage = [&](char const * entry) {
        return hs::ShaderCompileInfo{.source = source, .entry_point = entry, .expected_push_layout = hs::shaders::triangle_raygen::push_layout};
    };
    if (query)
    {
        auto result = manager.add_compute_pipeline({
            .source = source,
            .entry_point = hs::shaders::triangle_query::source_entry,
            .expected_push_layout = hs::shaders::triangle_query::push_layout,
            .expected_thread_group_size = hs::shaders::triangle_query::thread_group_size,
            .push_data_size = sizeof(Params),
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
        auto result = manager.add_ray_tracing_pipeline({
            .ray_gen_infos = {stage("raygen")},
            .closest_hit_infos = {stage("closestHit"), stage("secondMaterial")},
            .miss_hit_infos = {stage("miss")},
            .shader_groups_infos = {groups.begin(), groups.end()},
            .max_ray_recursion_depth = 1,
            .push_data_size = sizeof(Params),
            .name = "triangle",
        });
        if (result.is_err())
        {
            std::cerr << result.message() << '\n';
            return 1;
        }
        pipeline = result.value();
    }
#endif
    if (pipeline)
        sbt = pipeline->create_default_sbt();

    auto const vertices = upload_triangle(device, 0.f);
    auto const triangles = triangle_geometry(device.device_address(vertices).value());
    auto const blas_sizes = device.blas_build_sizes({.geometries = std::span<hs::BlasTriangleGeometryInfo const>{triangles}});
    auto const instance_count = materials ? 2u : 1u;
    auto const width = instance_count + 1;
    auto const tlas_sizes = device.tlas_build_sizes({.instances = std::array{hs::TlasInstanceInfo{.count = instance_count}}});
    hs::u64 const alignment = device.properties().acceleration_structure_properties.value().min_acceleration_structure_scratch_offset_alignment;
    auto const scene = Triangle{
        .compute = compute,
        .pipeline = pipeline,
        .sbt = sbt,
        .vertices = vertices,
        .readback = device.create_buffer({
            .size = width * sizeof(hs::u32),
            .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM,
            .name = "hit and miss",
        }),
        .indirect_args = indirect ? upload(device, std::array{width, 1u, 1u}, "ray dimensions") : hs::BufferId{},
        .instance_count = instance_count,
        .blas_size = blas_sizes.acceleration_structure_size,
        .tlas_size = tlas_sizes.acceleration_structure_size,
        .scratch_size = std::max(blas_sizes.build_scratch_size, tlas_sizes.build_scratch_size) + alignment - 1,
        .scratch_alignment = alignment,
    };
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
    bool const passed = graph ? run_graph(device, scene, persistent) : run_explicit(device, scene);
#else
    bool const passed = run_explicit(device, scene);
#endif
    if (pipeline)
        device.destroy_buffer(sbt.buffer);
    if (indirect)
        device.destroy_buffer(scene.indirect_args);
    device.destroy_buffer(scene.readback);
    device.destroy_buffer(vertices);
    device.collect_garbage();
    return passed ? 0 : 1;
}
