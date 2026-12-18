#pragma once

#include "impl_core.hpp"

#include <hatsune/pipeline.hpp>

using namespace hatsune;

static inline constexpr usize pipeline_manager_MAX_ATTACHMENTS = 16;

struct PipelineZombie
{
    VkPipeline vk_pipeline = {};
};

struct ImplPipeline : ImplHandle
{
    daxa_Device device = {};
    VkPipeline vk_pipeline = {};
    VkPipelineLayout vk_pipeline_layout = {};

    template <typename Pipeline>
    static void zero_ref_callback(ImplHandle const * handle);
};

struct daxa_ImplRasterPipeline final : ImplPipeline
{
    RasterPipelineInfo info = {};
};

struct daxa_ImplComputePipeline final : ImplPipeline
{
    ComputePipelineInfo info = {};
};

struct ImplRayTracingPipeline : ImplPipeline
{
    RayTracingPipelineInfo info = {};
    std::vector<ShaderInfo> shaders;
    std::vector<RayTracingShaderGroupInfo> shader_groups;
    std::vector<RayTracingPipelineLibrary> libraries;

    void retain_metadata();
};

struct daxa_ImplRayTracingPipeline final : ImplRayTracingPipeline {};
struct daxa_ImplRayTracingPipelineLibrary final : ImplRayTracingPipeline {};
