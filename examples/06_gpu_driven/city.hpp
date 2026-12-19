#pragma once

#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/cull.hpp>
#include <hatsune_shaders/city_vs.hpp>

namespace hs = hatsune;
namespace cs = hs::shaders::cull;
namespace vs = hs::shaders::city_vs;

constexpr hs::u32 side = 128, capacity = side * side;
constexpr auto visible_bytes = capacity * sizeof(hs::u32);
constexpr hs::u32 stride = 4 * sizeof(hs::u32);
constexpr auto command_bytes = capacity * stride;
constexpr hs::Extent3D size{1024, 576, 1};
constexpr auto color_format = hs::Format::R8G8B8A8_UNORM;
constexpr auto depth_format = hs::Format::D32_SFLOAT;

struct City
{
    hs::Device device;
    hs::ComputePipeline culling;
    hs::RasterPipeline buildings;
    hs::BufferId pixels, statistics;

    ~City()
    {
        device.destroy_buffer(statistics);
        device.destroy_buffer(pixels);
        device.collect_garbage();
    }

    void cull(hs::CommandRecorder & cmd, cs::Params params) const;
    void draw(hs::CommandRecorder & cmd, vs::Params params, hs::BufferId commands, hs::BufferId count,
              hs::ImageViewId color, hs::ImageViewId depth) const;
    void manual();
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
    void graph();
#endif
};
