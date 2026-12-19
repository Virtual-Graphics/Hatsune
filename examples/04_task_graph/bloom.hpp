#pragma once

#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/horizontal.hpp>
#include <hatsune_shaders/combine.hpp>

namespace hs = hatsune;
namespace horizontal = hs::shaders::horizontal;
namespace combine = hs::shaders::combine;

constexpr hs::u32 width = 769, height = 433;
constexpr auto bytes = width * height * sizeof(hs::u32);
constexpr auto scratch_bytes = width * height * 4 * sizeof(float);

struct Bloom
{
    hs::Device device;
    hs::ComputePipeline filter, composite;
    hs::BufferId upload, readback;

    void manual();
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
    void graph();
    void mixed();
#endif
};

// The entry points have the same dispatch dimensions, not necessarily the same workgroup size.
constexpr auto groups(std::array<hs::u32, 3> shape) -> hs::DispatchInfo
{
    return {(width + shape[0] - 1) / shape[0], (height + shape[1] - 1) / shape[1], 1};
}
