#ifndef __DAXA_PIPELINE_H__
#define __DAXA_PIPELINE_H__

#include "types.h"
#include <hatsune/pipeline.hpp>

typedef struct
{
    uint32_t const * byte_code;
    uint32_t byte_code_size;
    VkPipelineShaderStageCreateFlags create_flags;
    daxa_Optional(uint32_t) required_subgroup_size;
    daxa_SmallString entry_point;
} daxa_ShaderInfo;

// Ray tracing creation uses the native C++ description without a parallel ABI.
using daxa_RayTracingPipelineInfo = hatsune::RayTracingPipelineInfo;

// out_blob must be the size of the group_count * raytracing_properties.shaderGroupHandleSize
// if group_count is -1, this function will infer it from the groups specified in pipeline creation
daxa_Result
daxa_ray_tracing_pipeline_get_shader_group_handles(daxa_RayTracingPipeline pipeline, void *out_blob, uint32_t first_group, int32_t group_count);

uint64_t
daxa_ray_tracing_pipeline_inc_refcnt(daxa_RayTracingPipeline pipeline);
uint64_t
daxa_ray_tracing_pipeline_dec_refcnt(daxa_RayTracingPipeline pipeline);

// out_blob must be the size of the group_count * raytracing_properties.shaderGroupHandleSize
// if group_count is -1, this function will infer it from the groups specified in pipeline creation
daxa_Result
daxa_ray_tracing_pipeline_library_get_shader_group_handles(daxa_RayTracingPipelineLibrary pipeline_library, void *out_blob, uint32_t first_group, int32_t group_count);

uint64_t
daxa_ray_tracing_pipeline_library_inc_refcnt(daxa_RayTracingPipelineLibrary pipeline_library);
uint64_t
daxa_ray_tracing_pipeline_library_dec_refcnt(daxa_RayTracingPipelineLibrary pipeline_library);

// COMPUTE PIPELINE

typedef struct
{
    daxa_ShaderInfo shader_info;
    uint32_t push_constant_size;
    daxa_SmallString name;
} daxa_ComputePipelineInfo;

static daxa_ComputePipelineInfo const DAXA_DEFAULT_COMPUTE_PIPELINE_INFO = {
    .shader_info = DAXA_ZERO_INIT,
    .push_constant_size = DAXA_MAX_PUSH_CONSTANT_BYTE_SIZE,
    .name = DAXA_ZERO_INIT,
};

daxa_ComputePipelineInfo const *
daxa_compute_pipeline_info(daxa_ComputePipeline compute_pipeline);

uint64_t
daxa_compute_pipeline_inc_refcnt(daxa_ComputePipeline pipeline);
uint64_t
daxa_compute_pipeline_dec_refcnt(daxa_ComputePipeline pipeline);

// RASTER PIPELINE

typedef struct
{
    VkFormat depth_attachment_format;
    daxa_Bool8 enable_depth_write;
    VkCompareOp depth_test_compare_op;
    float min_depth_bounds;
    float max_depth_bounds;
} daxa_DepthTestInfo;

static daxa_DepthTestInfo const DAXA_DEFAULT_DEPTH_TEST_INFO = {
    .depth_attachment_format = VK_FORMAT_UNDEFINED,
    .enable_depth_write = 0,
    .depth_test_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL,
    .min_depth_bounds = 0.0f,
    .max_depth_bounds = 1.0f,
};

typedef struct
{
    VkConservativeRasterizationModeEXT mode;
    float size;
} daxa_ConservativeRasterInfo;

typedef struct
{
    VkLineRasterizationModeKHR mode;
    daxa_Bool8 stippled;
    uint32_t stipple_factor;
    uint16_t stipple_pattern;
} daxa_LineRasterInfo;

typedef struct
{
    VkPrimitiveTopology primitive_topology;
    daxa_Bool8 primitive_restart_enable;
    VkPolygonMode polygon_mode;
    VkCullModeFlags face_culling;
    VkFrontFace front_face_winding;
    daxa_Bool8 depth_clamp_enable;
    daxa_Bool8 rasterizer_discard_enable;
    daxa_Bool8 depth_bias_enable;
    float depth_bias_constant_factor;
    float depth_bias_clamp;
    float depth_bias_slope_factor;
    float line_width;
    daxa_Optional(daxa_ConservativeRasterInfo) conservative_raster_info;
    daxa_Optional(daxa_LineRasterInfo) line_raster_info;
    daxa_Optional(VkSampleCountFlagBits) static_state_sample_count;
} daxa_RasterizerInfo;

static daxa_RasterizerInfo const DAXA_DEFAULT_RASTERIZATION_INFO = {
    .primitive_topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    .primitive_restart_enable = 0,
    .polygon_mode = VK_POLYGON_MODE_FILL,
    .face_culling = VK_CULL_MODE_NONE,
    .front_face_winding = VK_FRONT_FACE_CLOCKWISE,
    .depth_clamp_enable = 0,
    .rasterizer_discard_enable = 0,
    .depth_bias_enable = 0,
    .depth_bias_constant_factor = 0.0f,
    .depth_bias_clamp = 0.0f,
    .depth_bias_slope_factor = 0.0f,
    .line_width = 1.0f,
    .conservative_raster_info = {.value = DAXA_ZERO_INIT, .has_value = 0},
    .line_raster_info = {.value = DAXA_ZERO_INIT, .has_value = 0},
    .static_state_sample_count = {.value = VK_SAMPLE_COUNT_1_BIT, .has_value = 1},
};

// should be moved in c++ from types to pipeline.hpp.
typedef struct
{
    VkBlendFactor src_color_blend_factor;
    VkBlendFactor dst_color_blend_factor;
    VkBlendOp color_blend_op;
    VkBlendFactor src_alpha_blend_factor;
    VkBlendFactor dst_alpha_blend_factor;
    VkBlendOp alpha_blend_op;
    VkColorComponentFlags color_write_mask;
} daxa_BlendInfo;

static daxa_BlendInfo const DAXA_DEFAULT_BLEND_INFO = {
    .src_color_blend_factor = VK_BLEND_FACTOR_ONE,
    .dst_color_blend_factor = VK_BLEND_FACTOR_ZERO,
    .color_blend_op = VK_BLEND_OP_ADD,
    .src_alpha_blend_factor = VK_BLEND_FACTOR_ONE,
    .dst_alpha_blend_factor = VK_BLEND_FACTOR_ZERO,
    .alpha_blend_op = VK_BLEND_OP_ADD,
    .color_write_mask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
};

typedef struct
{
    VkFormat format;
    daxa_Optional(daxa_BlendInfo) blend;
} daxa_RenderAttachment;

typedef struct
{
    uint32_t control_points;
    VkTessellationDomainOrigin origin;
} daxa_TesselationInfo;

typedef struct
{
    daxa_Optional(daxa_ShaderInfo) mesh_shader_info;
    daxa_Optional(daxa_ShaderInfo) vertex_shader_info;
    daxa_Optional(daxa_ShaderInfo) tesselation_control_shader_info;
    daxa_Optional(daxa_ShaderInfo) tesselation_evaluation_shader_info;
    daxa_Optional(daxa_ShaderInfo) fragment_shader_info;
    daxa_Optional(daxa_ShaderInfo) task_shader_info;
    daxa_FixedList(daxa_RenderAttachment, 8) color_attachments;
    daxa_Optional(daxa_DepthTestInfo) depth_test;
    daxa_Optional(daxa_TesselationInfo) tesselation;
    daxa_RasterizerInfo raster;
    uint32_t push_constant_size;
    daxa_SmallString name;
} daxa_RasterPipelineInfo;

static daxa_RasterPipelineInfo const DAXA_DEFAULT_RASTERIZER_PIPELINE_INFO = {
    .mesh_shader_info = DAXA_ZERO_INIT,
    .vertex_shader_info = DAXA_ZERO_INIT,
    .tesselation_control_shader_info = DAXA_ZERO_INIT,
    .tesselation_evaluation_shader_info = DAXA_ZERO_INIT,
    .fragment_shader_info = DAXA_ZERO_INIT,
    .task_shader_info = DAXA_ZERO_INIT,
    .color_attachments = DAXA_ZERO_INIT,
    .depth_test = DAXA_ZERO_INIT,
    .tesselation = DAXA_ZERO_INIT,
    .raster = DAXA_ZERO_INIT,
    .push_constant_size = DAXA_MAX_PUSH_CONSTANT_BYTE_SIZE,
    .name = DAXA_ZERO_INIT,
};

daxa_RasterPipelineInfo const *
daxa_raster_pipeline_info(daxa_RasterPipeline raster_pipeline);

uint64_t
daxa_raster_pipeline_inc_refcnt(daxa_RasterPipeline pipeline);
uint64_t
daxa_raster_pipeline_dec_refcnt(daxa_RasterPipeline pipeline);

#endif // #ifndef __DAXA_PIPELINE_H__
