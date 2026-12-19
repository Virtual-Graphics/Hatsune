#pragma once

#include "scene.hpp"

#include <hatsune/utils/task_graph.hpp>
#include <hatsune/utils/pipeline_manager.hpp>

#include <memory>
#include <optional>
#include <span>

struct Pipelines
{
    explicit Pipelines(hs::Device const & device, hs::Format surface = hs::Format::UNDEFINED);
    hs::PipelineManager manager;
    std::shared_ptr<hs::RasterPipeline> forward, sky, composite;
    std::shared_ptr<hs::ComputePipeline> tonemap;
};

struct View
{
    float yaw = 0;
    float pitch = 0.19f;
    float distance = 6.1f;
    float seconds = 0;
    float exposure = 1;
};

// One graph per reusable slot. Callbacks refer to the slot, scene and live pipelines,
// never to an acquired image ID or a snapshot of a shader object.
struct Frame
{
    Frame(Scene const & scene, Pipelines const & pipelines, hs::Extent2D extent, std::optional<hs::Swapchain> swapchain = {});
    ~Frame();
    Frame(Frame const &) = delete;
    Frame & operator=(Frame const &) = delete;

    void render(View view, hs::ImageId image = {});
    auto pixels() const -> std::span<hs::u8 const>;

  private:
    hs::Device device;
    hs::Extent2D extent;
    hs::ExternalTaskImage backbuffer;
    hs::BufferId readback{};
    hs::TaskGraph graph;
    hs::TaskGraphExecution completion{};
    View view{};
    auto draw_params() const;
};

#ifdef HATSUNE_SAMPLE_WINDOW
auto run_window(hs::Device & device, bool smoke) -> int;
#endif
