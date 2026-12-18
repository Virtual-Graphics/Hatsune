#pragma once

#include <hatsune/hatsune.hpp>

#include <array>
#include <memory>

namespace hs = hatsune;

struct Params
{
    hs::TlasId tlas;
    hs::DeviceAddress results;
};

// Both paths use exactly the same geometry description, shaders and ray coordinates.
struct Triangle
{
    std::shared_ptr<hs::ComputePipeline> compute;
    std::shared_ptr<hs::RayTracingPipeline> pipeline;
    hs::RayTracingPipeline::SbtPair sbt = {};
    hs::BufferId vertices;
    hs::BufferId readback;
    hs::u64 blas_size;
    hs::u64 tlas_size;
    hs::u64 scratch_size;
    hs::u64 scratch_alignment;

    auto aligned_scratch(hs::DeviceAddress address) const -> hs::DeviceAddress
    {
        return (address + scratch_alignment - 1) & ~(scratch_alignment - 1);
    }

    void trace(hs::CommandRecorder & recorder, Params params) const;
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
