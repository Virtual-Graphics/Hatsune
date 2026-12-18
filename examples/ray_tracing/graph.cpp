#include "triangle.hpp"

#include <hatsune/utils/task_graph.hpp>

// The graph owns the acceleration structures and scratch. No manual barriers are recorded.
auto run_graph(hs::Device & device, Triangle const & scene, bool persistent) -> bool
{
    auto vertex_input = hs::ExternalTaskBuffer({.buffer = scene.vertices, .name = "vertices"});
    auto graph = hs::TaskGraph({.device = device, .alias_transients = true, .name = "triangle rays"});
    auto const vertices = graph.register_buffer(vertex_input);
    auto const readback = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = scene.readback, .name = "readback"}));
    auto const lifetime = persistent ? hs::TaskResourceLifetimeType::PERSISTENT : hs::TaskResourceLifetimeType::TRANSIENT;
    auto const blas = graph.create_task_blas({.size = scene.blas_size, .lifetime_type = lifetime, .name = "triangle"});
    auto const tlas = graph.create_task_tlas({.size = scene.tlas_size, .lifetime_type = lifetime, .name = "scene"});
    auto const scratch = graph.create_task_buffer({.size = scene.scratch_size, .name = "shared AS scratch"});
    auto const output = graph.create_task_buffer({.size = scene.width() * sizeof(hs::u32), .name = "ray results"});

    auto build_blas = [=, &scene](hs::TaskInterface ti)
    {
        auto const triangles = triangle_geometry(ti.device_address(vertices).value());
        auto const build = hs::BlasBuildInfo{
            .dst_blas = ti.id(blas),
            .geometries = std::span<hs::BlasTriangleGeometryInfo const>{triangles},
            .scratch_data = scene.aligned_scratch(ti.device_address(scratch).value()),
        };
        ti.recorder.build_acceleration_structures({.blas_build_infos = std::array{build}});
    };
    graph.add_task(hs::AccelerationStructureBuildTask("build BLAS")
                       .reads(vertices)
                       .reads_writes(scratch)
                       .writes(blas)
                       .executes(build_blas));

    auto build_tlas = [=, &scene](hs::TaskInterface ti)
    {
        // The graph resolves the BLAS address at execution, not at task declaration.
        auto const instance = scene.instances(ti.device_address(blas).value());
        auto const upload = ti.allocator->allocate_fill(instance, 16).value();
        auto const instances = std::array{hs::TlasInstanceInfo{.data = upload.device_address, .count = scene.instance_count}};
        auto const build = hs::TlasBuildInfo{
            .dst_tlas = ti.id(tlas),
            .instances = instances,
            .scratch_data = scene.aligned_scratch(ti.device_address(scratch).value()),
        };
        ti.recorder.build_acceleration_structures({.tlas_build_infos = std::array{build}});
    };
    graph.add_task(hs::AccelerationStructureBuildTask("build TLAS")
                       .reads(blas)
                       .reads_writes(scratch)
                       .writes(tlas)
                       .executes(build_tlas));

    hs::TaskBufferView dimensions = {};
    if (!scene.indirect_args.is_empty())
    {
        // Copy to graph-owned storage to exercise TRANSFER_WRITE -> INDIRECT_COMMAND_READ.
        auto const source = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = scene.indirect_args, .name = "dimensions upload"}));
        dimensions = graph.create_task_buffer({.size = 3 * sizeof(hs::u32), .name = "ray dimensions"});
        graph.copy_buffer_to_buffer({.src_buffer = source, .dst_buffer = dimensions});
    }

    // Traversal follows the TLAS's embedded BLAS address. Keep both live even with aliasing enabled.
    auto trace = [=, &scene](hs::TaskInterface ti)
    {
        auto const indirect = dimensions.is_empty() ? 0 : ti.device_address(dimensions).value();
        Params params{};
        ti.bind(params.tlas, tlas);
        ti.bind(params.results, output);
        scene.trace(ti.recorder, params, indirect);
    };
    if (scene.compute)
    {
        graph.add_task(hs::ComputeTask("ray query").reads(blas, tlas).writes(output).executes(trace));
    }
    else
    {
        auto const sbt = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = scene.sbt.buffer, .name = "SBT"}));
        auto task = hs::RayTracingTask("trace rays");
        task.reads(blas, tlas, sbt).writes(output);
        if (!dimensions.is_empty())
            task.reads(hs::TaskStages::INDIRECT_COMMAND_READ, dimensions);
        graph.add_task(task.executes(trace));
    }
    graph.copy_buffer_to_buffer({.src_buffer = output, .dst_buffer = readback});
    graph.add_task(hs::TransferTask("host read").reads(hs::TaskStages::HOST, readback).executes([](hs::TaskInterface) {}));
    graph.submit({});
    graph.complete({});

    graph.execute({}).wait(device);
    if (!scene.check(device))
        return false;

    // Replay the compiled graph with another vertex buffer: stale input or readback must fail.
    auto const shifted = upload_triangle(device, 2.f);
    vertex_input.set_buffer(shifted);
    graph.execute({}).wait(device);
    bool const passed = scene.check(device, true);
    device.destroy_buffer(shifted);
    return passed;
}
