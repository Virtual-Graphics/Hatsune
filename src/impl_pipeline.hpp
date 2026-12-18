#pragma once

#include "impl_core.hpp"

#include <hatsune/pipeline.hpp>

namespace hatsune
{

    struct PipelineZombie
    {
        VkPipeline vk_pipeline = {};
        std::array<VkShaderEXT, 6> shader_objects = {};
    };

    struct ImplPipeline : ImplHandle
    {
        ImplDevice * device = {};
        VkPipeline vk_pipeline = {};
        std::array<VkShaderEXT, 6> shader_objects = {};

        template <typename Pipeline>
        static void destroy(ImplHandle const * handle);
    };

    struct ImplRasterPipeline final : ImplPipeline
    {
        static constexpr auto zero_ref_callback = &destroy<ImplRasterPipeline>;
        static constexpr std::array stages{
            VK_SHADER_STAGE_VERTEX_BIT,
            VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
            VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
            VK_SHADER_STAGE_FRAGMENT_BIT,
            VK_SHADER_STAGE_TASK_BIT_EXT,
            VK_SHADER_STAGE_MESH_BIT_EXT,
        };
        RasterPipelineInfo info = {};
    };

    struct ImplComputePipeline final : ImplPipeline
    {
        static constexpr auto zero_ref_callback = &destroy<ImplComputePipeline>;
        ComputePipelineInfo info = {};
    };

    struct ImplRayTracingBase : ImplPipeline
    {
        RayTracingPipelineInfo info = {};
        std::vector<ShaderInfo> shaders;
        std::vector<RayTracingShaderGroupInfo> shader_groups;
        std::vector<RayTracingPipelineLibrary> libraries;

        void retain_metadata();
    };

    struct ImplRayTracingPipeline final : ImplRayTracingBase
    {
        static constexpr auto zero_ref_callback = &destroy<ImplRayTracingPipeline>;
        u64 sbt_id = {};
    };
    struct ImplRayTracingPipelineLibrary final : ImplRayTracingBase
    {
        static constexpr auto zero_ref_callback = &destroy<ImplRayTracingPipelineLibrary>;
    };
} // namespace hatsune
