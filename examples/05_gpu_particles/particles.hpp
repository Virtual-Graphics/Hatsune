#pragma once

#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/advance.hpp>
#include <hatsune_shaders/resolve.hpp>

namespace hs = hatsune;
namespace advance = hs::shaders::advance;
namespace resolve = hs::shaders::resolve;

constexpr hs::u32 width = 960, height = 540, count = 65536;
constexpr auto bytes = width * height * sizeof(hs::u32);
constexpr auto group = advance::thread_group_size[0];
constexpr auto tile = resolve::thread_group_size;
constexpr hs::DispatchInfo particles{(count + group - 1) / group, 1, 1};
constexpr hs::DispatchInfo screen{(width + tile[0] - 1) / tile[0], (height + tile[1] - 1) / tile[1], 1};

struct Galaxy
{
    hs::Device device;
    hs::ComputePipeline simulate, shade;
    hs::BufferId positions, pixels;

    ~Galaxy()
    {
        device.destroy_buffer(positions);
        device.destroy_buffer(pixels);
        device.collect_garbage();
    }

    void manual(hs::u32 steps);
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
    void graph(hs::u32 steps);
#endif
};
