#pragma once

#include "impl_core.hpp"

#include <hatsune/pipeline.hpp>

using namespace hatsune;

struct PipelineZombie
{
    VkPipeline vk_pipeline = {};
    std::array<VkShaderEXT, 6> shader_objects = {};
};

struct ImplPipeline : ImplHandle
{
    daxa_Device device = {};
    VkPipeline vk_pipeline = {};
    std::array<VkShaderEXT, 6> shader_objects = {};

    template <typename Pipeline>
    static void zero_ref_callback(ImplHandle const * handle);
};

struct daxa_ImplRasterPipeline final : ImplPipeline
{
    static constexpr std::array stages{
        VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
        VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT, VK_SHADER_STAGE_FRAGMENT_BIT,
        VK_SHADER_STAGE_TASK_BIT_EXT, VK_SHADER_STAGE_MESH_BIT_EXT,
    };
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

struct daxa_ImplRayTracingPipeline final : ImplRayTracingPipeline
{
    u64 sbt_id = {};
};
struct daxa_ImplRayTracingPipelineLibrary final : ImplRayTracingPipeline {};
