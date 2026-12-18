#pragma once

#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/triangle_raygen.hpp>

#include <array>
#include <memory>

namespace hs = hatsune;

using Params = hs::shaders::triangle_raygen::Params;
static_assert(hs::shaders::triangle_raygen::heap_bindings == std::array{5u});

// Both paths use exactly the same geometry description, shaders and ray coordinates.
struct Triangle
{
    std::shared_ptr<hs::ComputePipeline> compute;
    std::shared_ptr<hs::RayTracingPipeline> pipeline;
    hs::RayTracingPipeline::SbtPair sbt = {};
    hs::BufferId vertices;
    hs::BufferId readback;
    hs::BufferId indirect_args;
    hs::u32 instance_count;
    hs::u64 blas_size;
    hs::u64 tlas_size;
    hs::u64 scratch_size;
    hs::u64 scratch_alignment;

    auto aligned_scratch(hs::DeviceAddress address) const -> hs::DeviceAddress
    {
        return (address + scratch_alignment - 1) & ~(scratch_alignment - 1);
    }

    // One ray per instance and one extra ray outside the scene.
    auto width() const -> hs::u32 { return instance_count + 1; }

    auto instances(hs::DeviceAddress blas) const
    {
        auto const first = hs::BlasInstanceData{.blas_device_address = blas};
        auto second = first;
        second.transform[0][3] = 2.f;
        second.instance_shader_binding_table_record_offset = 1;
        return std::array{first, second};
    }

    void trace(hs::CommandRecorder & recorder, Params params, hs::DeviceAddress indirect) const;
    auto check(hs::Device & device, bool shifted = false) const -> bool;
};

inline auto triangle_geometry(hs::DeviceAddress vertices)
{
    return std::array{hs::BlasTriangleGeometryInfo{
        .vertex_data = vertices,
        .max_vertex = 2,
        .index_type = hs::IndexType::none,
        .count = 1,
    }};
}

auto upload_triangle(hs::Device & device, float x_offset) -> hs::BufferId;
auto run_graph(hs::Device & device, Triangle const & scene, bool persistent) -> bool;
