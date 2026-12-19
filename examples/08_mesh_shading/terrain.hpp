#pragma once

#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/terrain_direct.hpp>

namespace hs = hatsune;
namespace mesh = hs::shaders::terrain_direct;

constexpr hs::Extent3D extent{1280, 720, 1};
constexpr auto color_format = hs::Format::R8G8B8A8_UNORM;
constexpr auto depth_format = hs::Format::D32_SFLOAT;
constexpr hs::u32 columns = 65, rows = 43;
constexpr hs::u32 tile_count = columns * rows;
constexpr auto flag_bytes = tile_count * sizeof(hs::u32);
constexpr auto pixel_bytes = extent.x * extent.y * 4;

struct Terrain
{
    hs::Device device;
    hs::RasterPipeline sky, terrain;
    hs::BufferId pixels, flags;
    bool use_task, show_meshlets;

    ~Terrain()
    {
        device.destroy_buffer(flags);
        device.destroy_buffer(pixels);
        device.collect_garbage();
    }

    void draw(hs::CommandRecorder & cmd, hs::ImageViewId color, hs::ImageViewId depth, hs::DeviceAddress emitted) const;
    void manual();
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
    void graph();
#endif
};
