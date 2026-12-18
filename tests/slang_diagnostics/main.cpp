#include <hatsune/hatsune.hpp>
#include <hatsune/utils/pipeline_manager.hpp>

#include <iostream>
#include <string_view>

namespace hs = hatsune;

auto main() -> int
{
    auto instance = hs::create_instance({});
    auto const selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    std::cout << "Device: " << device.properties().device_name << '\n';
    auto manager = hs::PipelineManager({.device = device});
    auto expect_error = [](auto const & result, std::string_view expected)
    {
        if (result.is_err() && result.message().contains(expected))
            return true;
        std::cerr << "Expected '" << expected << "', got: " << result.to_string() << '\n';
        return false;
    };

    if (!expect_error(manager.add_compute_pipeline({.source = hs::ShaderFile{"invalid.glsl"}}), "Only .slang") ||
        !expect_error(manager.add_compute_pipeline({}), "Missing Slang shader source"))
        return 1;

    auto const code = hs::ShaderCode{R"(
        [shader("vertex")] float4 vertex() : SV_Position { return float4(0, 0, 0, 1); }
        [shader("compute")] [numthreads(1, 1, 1)] void compute() {}
    )"};
    if (!expect_error(manager.add_compute_pipeline({.source = code, .entry_point = "compute", .push_data_size = 3}), "not a multiple of 4") ||
        !expect_error(manager.add_compute_pipeline({.source = code, .entry_point = "compute", .push_data_size = hs::MAX_PUSH_DATA_SIZE + 4}), "exceeds the maximum size") ||
        !expect_error(manager.add_compute_pipeline({.source = code, .entry_point = "vertex"}), "Expected stage comp") ||
        !expect_error(manager.add_compute_pipeline({.source = code, .entry_point = "missing"}), "Failed to find entry point"))
        return 1;

    if ((device.properties().implicit_features & hs::ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE) == hs::ImplicitFeatureFlagBits::NONE &&
        !expect_error(manager.add_ray_tracing_pipeline({}), "does not support ray tracing pipelines"))
        return 1;

    // An earlier diagnostic must not poison a subsequent valid compile on this thread.
    auto result = manager.add_compute_pipeline({.source = code, .entry_point = "compute"});
    if (result.is_err())
    {
        std::cerr << result.message() << '\n';
        return 1;
    }
    return 0;
}
