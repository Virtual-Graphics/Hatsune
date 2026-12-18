#include "impl_core.hpp"

#include "impl_device.hpp"
#include "impl_pipeline.hpp"
#include "impl_instance.hpp"

#include <atomic>

static auto create_shader_object(daxa_Device device, ShaderInfo & shader, VkShaderStageFlagBits stage, VkShaderStageFlags next,
                                 SmallString const & name, VkShaderEXT & out, VkShaderCreateFlagsEXT flags = {}) -> daxa_Result
{
    if (shader.required_subgroup_size.has_value() && !(device->properties.required_subgroup_size_stages & stage))
        return DAXA_RESULT_ERROR_FEATURE_NOT_PRESENT;
    if ((shader.create_flags & ShaderCreateFlagBits::ALLOW_VARYING_SUBGROUP_SIZE) != ShaderCreateFlagBits::NONE)
        flags |= VK_SHADER_CREATE_ALLOW_VARYING_SUBGROUP_SIZE_BIT_EXT;
    if ((shader.create_flags & ShaderCreateFlagBits::REQUIRE_FULL_SUBGROUPS) != ShaderCreateFlagBits::NONE)
        flags |= VK_SHADER_CREATE_REQUIRE_FULL_SUBGROUPS_BIT_EXT;
    auto mapping = device->gpu_sro_table.shader_mapping;
    VkShaderRequiredSubgroupSizeCreateInfoEXT const subgroup{
        .sType = VK_STRUCTURE_TYPE_SHADER_REQUIRED_SUBGROUP_SIZE_CREATE_INFO_EXT,
        .requiredSubgroupSize = shader.required_subgroup_size.value_or(0),
    };
    if (shader.required_subgroup_size.has_value())
        mapping.pNext = &subgroup;
    VkShaderCreateInfoEXT const create{
        .sType = VK_STRUCTURE_TYPE_SHADER_CREATE_INFO_EXT,
        .pNext = &mapping,
        .flags = flags | VK_SHADER_CREATE_DESCRIPTOR_HEAP_BIT_EXT,
        .stage = stage,
        .nextStage = next,
        .codeType = VK_SHADER_CODE_TYPE_SPIRV_EXT,
        .codeSize = shader.byte_code_size * sizeof(u32),
        .pCode = shader.byte_code,
        .pName = shader.entry_point.c_str(),
    };
    auto const result = device->vkCreateShadersEXT(device->vk_device, 1, &create, nullptr, &out);
    if (result != VK_SUCCESS)
        return static_cast<daxa_Result>(result);
    // The caller owns the input SPIR-V and may discard it immediately.
    shader.byte_code = nullptr;
    shader.byte_code_size = 0;
    if (device->vkSetDebugUtilsObjectNameEXT && !name.view().empty())
    {
        VkDebugUtilsObjectNameInfoEXT const debug{
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
            .objectType = VK_OBJECT_TYPE_SHADER_EXT,
            .objectHandle = std::bit_cast<u64>(out),
            .pObjectName = name.c_str(),
        };
        device->vkSetDebugUtilsObjectNameEXT(device->vk_device, &debug);
    }
    return DAXA_RESULT_SUCCESS;
}

static auto valid_push_data_size(u32 size) -> bool
{
    return size <= hatsune::MAX_PUSH_DATA_SIZE && size % 4 == 0;
}

// --- Begin API Functions ---

auto daxa_dvc_create_raster_pipeline(daxa_Device device, daxa_RasterPipelineInfo const * info, daxa_RasterPipeline * out_pipeline) -> daxa_Result
{
    daxa_ImplRasterPipeline ret = {};
    if (!valid_push_data_size(info->push_data_size))
        return DAXA_RESULT_PUSH_DATA_RANGE_EXCEEDED;
    ret.device = device;
    ret.info = *reinterpret_cast<RasterPipelineInfo const *>(info);
    auto & state = ret.info;
    bool const mesh = state.mesh_shader_info.has_value();
    bool const task = state.task_shader_info.has_value();
    bool const tess = state.tesselation_control_shader_info.has_value();
    if (mesh == state.vertex_shader_info.has_value() || (task && !mesh) || (tess && mesh) ||
        tess != state.tesselation_evaluation_shader_info.has_value())
        return DAXA_RESULT_ERROR_INITIALIZATION_FAILED;
    auto const features = device->properties.implicit_features;
    if ((mesh && !(features & DAXA_IMPLICIT_FEATURE_FLAG_MESH_SHADER)) ||
        (state.raster.line_raster_info.has_value() && !(features & DAXA_IMPLICIT_FEATURE_FLAG_LINE_RASTERIZATION)) ||
        (state.raster.conservative_raster_info.has_value() && !(features & DAXA_IMPLICIT_FEATURE_FLAG_CONSERVATIVE_RASTERIZATION)))
        return DAXA_RESULT_ERROR_FEATURE_NOT_PRESENT;

    // Bind the complete set, including null entries for stages used by a previous draw.
    auto const sources = std::array{&state.vertex_shader_info, &state.tesselation_control_shader_info,
                                    &state.tesselation_evaluation_shader_info, &state.fragment_shader_info,
                                    &state.task_shader_info, &state.mesh_shader_info};
    VkShaderStageFlags const fragment = state.fragment_shader_info.has_value() ? VK_SHADER_STAGE_FRAGMENT_BIT : 0;
    std::array<VkShaderStageFlags, 6> const next{
        tess ? VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT : fragment, VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
        fragment, 0, VK_SHADER_STAGE_MESH_BIT_EXT, fragment};
    for (usize i = 0; i < sources.size(); ++i)
    {
        if (!sources[i]->has_value())
            continue;
        auto const stage = daxa_ImplRasterPipeline::stages[i];
        auto const flags = stage == VK_SHADER_STAGE_MESH_BIT_EXT && !task ? VK_SHADER_CREATE_NO_TASK_SHADER_BIT_EXT : 0;
        auto const result = create_shader_object(device, sources[i]->value(), stage, next[i], state.name, ret.shader_objects[i], flags);
        if (result != DAXA_RESULT_SUCCESS)
        {
            for (auto shader : ret.shader_objects)
                if (shader)
                    device->vkDestroyShaderEXT(device->vk_device, shader, nullptr);
            return result;
        }
    }
    ret.ref_count = 1;
    device->inc_child_refcnt();
    *out_pipeline = new daxa_ImplRasterPipeline{};
    **out_pipeline = ret;
    return DAXA_RESULT_SUCCESS;
}

auto daxa_raster_pipeline_info(daxa_RasterPipeline self) -> daxa_RasterPipelineInfo const *
{
    return reinterpret_cast<daxa_RasterPipelineInfo const *>(&self->info);
}

auto daxa_raster_pipeline_inc_refcnt(daxa_RasterPipeline self) -> u64
{
    return self->inc_refcnt();
}

auto daxa_raster_pipeline_dec_refcnt(daxa_RasterPipeline self) -> u64
{
    return self->dec_refcnt(
        &ImplPipeline::zero_ref_callback<std::remove_pointer_t<decltype(self)>>,
        self->device->instance);
}

auto daxa_dvc_create_compute_pipeline(daxa_Device device, daxa_ComputePipelineInfo const * info, daxa_ComputePipeline * out_pipeline) -> daxa_Result
{
    daxa_ImplComputePipeline ret = {};
    if (!valid_push_data_size(info->push_data_size))
        return DAXA_RESULT_PUSH_DATA_RANGE_EXCEEDED;
    ret.device = device;
    ret.info = *reinterpret_cast<ComputePipelineInfo const *>(info);
    auto const result = create_shader_object(device, ret.info.shader_info, VK_SHADER_STAGE_COMPUTE_BIT, 0, ret.info.name, ret.shader_objects[0]);
    _DAXA_RETURN_IF_ERROR(result, result);
    ret.ref_count = 1;
    device->inc_child_refcnt();
    *out_pipeline = new daxa_ImplComputePipeline{};
    **out_pipeline = ret;
    return DAXA_RESULT_SUCCESS;
}

auto daxa_compute_pipeline_info(daxa_ComputePipeline self) -> daxa_ComputePipelineInfo const *
{
    return reinterpret_cast<daxa_ComputePipelineInfo const *>(&self->info);
}

auto daxa_compute_pipeline_inc_refcnt(daxa_ComputePipeline self) -> u64
{
    return self->inc_refcnt();
}

auto daxa_compute_pipeline_dec_refcnt(daxa_ComputePipeline self) -> u64
{
    return self->dec_refcnt(
        &ImplPipeline::zero_ref_callback<std::remove_pointer_t<decltype(self)>>,
        self->device->instance);
}

template <typename PipelineT, typename ImplPipelineT>
auto daxa_dvc_create_ray_tracing_pipeline_or_library(daxa_Device device, daxa_RayTracingPipelineInfo const * info, PipelineT * out_pipeline) -> daxa_Result
{
    ImplPipelineT ret = {};
    if (!valid_push_data_size(info->push_data_size))
        return DAXA_RESULT_PUSH_DATA_RANGE_EXCEEDED;
    ret.device = device;
    ret.info = *info;

    // Check if ray tracing is supported
    if ((device->properties.implicit_features & DAXA_IMPLICIT_FEATURE_FLAG_RAY_TRACING_PIPELINE) == 0)
    {
        _DAXA_DEBUG_BREAK
        return DAXA_RESULT_INVALID_WITHOUT_ENABLING_RAY_TRACING;
    }

    // Stages are the shader modules
    std::vector<VkPipelineShaderStageCreateInfo> stages = {};
    // Shader groups are made of stages targets: [general | triangles | procedural], types: [general | closest hit + any hit + intersection]
    std::vector<VkRayTracingShaderGroupCreateInfoKHR> groups = {};

    std::vector<VkShaderModule> vk_shader_modules = {};
    // NOTE: Temporarily holds 0 terminated strings, incoming strings are data + size, not null terminated!
    std::vector<std::unique_ptr<std::string>> entry_point_names = {};

    defer
    {
        for (auto & vk_shader_module : vk_shader_modules)
        {
            vkDestroyShaderModule(ret.device->vk_device, vk_shader_module, nullptr);
        }
    };

    u32 const raygen_count = static_cast<u32>(ret.info.ray_gen_shaders.size());
    u32 const intersection_count = static_cast<u32>(ret.info.intersection_shaders.size());
    u32 const any_hit_count = static_cast<u32>(ret.info.any_hit_shaders.size());
    u32 const callable_count = static_cast<u32>(ret.info.callable_shaders.size());
    u32 const closest_hit_count = static_cast<u32>(ret.info.closest_hit_shaders.size());
    u32 const miss_hit_count = static_cast<u32>(ret.info.miss_hit_shaders.size());
    u32 const all_stages_count = raygen_count + intersection_count + any_hit_count + callable_count + closest_hit_count + miss_hit_count;

    std::vector<VkPipelineShaderStageRequiredSubgroupSizeCreateInfo> require_subgroup_size_vkstructs = {};
    // Necessary to prevent re-allocation
    require_subgroup_size_vkstructs.reserve(all_stages_count);

    auto create_shader_module = [&](ShaderInfo const & shader_info, VkShaderStageFlagBits shader_stage) -> daxa_Result
    {
        VkShaderModule vk_shader_module = nullptr;
        VkShaderModuleCreateInfo const vk_shader_module_create_info{
            .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .pNext = nullptr,
            .flags = {},
            .codeSize = static_cast<u32>(shader_info.byte_code_size * sizeof(u32)),
            .pCode = shader_info.byte_code,
        };
        auto result = static_cast<daxa_Result>(vkCreateShaderModule(ret.device->vk_device, &vk_shader_module_create_info, nullptr, &vk_shader_module));
        _DAXA_RETURN_IF_ERROR(result, result);

        vk_shader_modules.push_back(vk_shader_module);
        entry_point_names.push_back(std::make_unique<std::string>(shader_info.entry_point.view().begin(), shader_info.entry_point.view().end()));

        bool const requested_required_subgroup_size = shader_info.required_subgroup_size.has_value();
        bool const supports_required_subgroup_size_for_stage = (device->properties.required_subgroup_size_stages & shader_stage) != 0;
        bool const uses_required_subgroup_size = requested_required_subgroup_size && supports_required_subgroup_size_for_stage;

        if (uses_required_subgroup_size)
            require_subgroup_size_vkstructs.push_back({
                .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO,
                .pNext = &device->gpu_sro_table.shader_mapping,
                .requiredSubgroupSize = shader_info.required_subgroup_size.value_or(0),
            });
        VkPipelineShaderStageCreateInfo const vk_pipeline_shader_stage_create_info{
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .pNext = uses_required_subgroup_size ? static_cast<void const *>(&require_subgroup_size_vkstructs.back()) : &device->gpu_sro_table.shader_mapping,
            .flags = std::bit_cast<VkPipelineShaderStageCreateFlags>(shader_info.create_flags),
            .stage = shader_stage,
            .module = vk_shader_module,
            .pName = entry_point_names.back()->c_str(),
            .pSpecializationInfo = nullptr,
        };
        stages.push_back(vk_pipeline_shader_stage_create_info);
        return DAXA_RESULT_SUCCESS;
    };

#define DAXA_DECL_TRY_CREATE_RAY_TRACING_MODULE(stage, NAME)                                            \
    auto result = create_shader_module(stage, VkShaderStageFlagBits::VK_SHADER_STAGE_##NAME##_BIT_KHR); \
    _DAXA_RETURN_IF_ERROR(result, result);

    for (u32 i = 0; i < raygen_count; ++i)
    {
        auto stage = ret.info.ray_gen_shaders.at(i);
        DAXA_DECL_TRY_CREATE_RAY_TRACING_MODULE(stage, RAYGEN)
    }

    for (u32 i = 0; i < intersection_count; ++i)
    {
        auto stage = ret.info.intersection_shaders.at(i);
        DAXA_DECL_TRY_CREATE_RAY_TRACING_MODULE(stage, INTERSECTION)
    }

    for (u32 i = 0; i < any_hit_count; ++i)
    {
        auto stage = ret.info.any_hit_shaders.at(i);
        DAXA_DECL_TRY_CREATE_RAY_TRACING_MODULE(stage, ANY_HIT)
    }

    for (u32 i = 0; i < callable_count; ++i)
    {
        auto stage = ret.info.callable_shaders.at(i);
        DAXA_DECL_TRY_CREATE_RAY_TRACING_MODULE(stage, CALLABLE)
    }

    for (u32 i = 0; i < closest_hit_count; ++i)
    {
        auto stage = ret.info.closest_hit_shaders.at(i);
        DAXA_DECL_TRY_CREATE_RAY_TRACING_MODULE(stage, CLOSEST_HIT)
    }

    for (u32 i = 0; i < miss_hit_count; ++i)
    {
        auto stage = ret.info.miss_hit_shaders.at(i);
        DAXA_DECL_TRY_CREATE_RAY_TRACING_MODULE(stage, MISS)
    }

    // Shader groups
    for (u32 i = 0; i < ret.info.shader_groups.size(); ++i)
    {
        auto shader_group = ret.info.shader_groups.at(i);
        auto const group = VkRayTracingShaderGroupCreateInfoKHR{
            .sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR,
            .pNext = nullptr,
            .type = static_cast<VkRayTracingShaderGroupTypeKHR>(shader_group.type),
            .generalShader = shader_group.general_shader_index,
            .closestHitShader = shader_group.closest_hit_shader_index,
            .anyHitShader = shader_group.any_hit_shader_index,
            .intersectionShader = shader_group.intersection_shader_index,
            .pShaderGroupCaptureReplayHandle = {},
        };
        groups.push_back(group);
    }

    u32 const group_count = static_cast<u32>(groups.size());
    u32 const stages_count = static_cast<u32>(stages.size());

    VkPipelineCreateFlags2CreateInfo heap_flags{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO,
        .flags = VK_PIPELINE_CREATE_2_DESCRIPTOR_HEAP_BIT_EXT,
    };

    VkRayTracingPipelineCreateInfoKHR vk_ray_tracing_pipeline_create_info{
        .sType = VK_STRUCTURE_TYPE_RAY_TRACING_PIPELINE_CREATE_INFO_KHR,
        .pNext = &heap_flags,
        .flags = {},
        .stageCount = stages_count,
        .pStages = stages.data(),
        .groupCount = group_count,
        .pGroups = groups.data(),
        .maxPipelineRayRecursionDepth = std::min(ret.info.max_ray_recursion_depth, ret.device->properties.ray_tracing_pipeline_properties.value.max_ray_recursion_depth),
        .pLibraryInfo = nullptr,
        .pLibraryInterface = nullptr,
        .pDynamicState = nullptr,
        .layout = VK_NULL_HANDLE,
        .basePipelineHandle = VK_NULL_HANDLE,
        .basePipelineIndex = 0,
    };

    VkRayTracingPipelineInterfaceCreateInfoKHR library_interface_info{
        .sType = VK_STRUCTURE_TYPE_RAY_TRACING_PIPELINE_INTERFACE_CREATE_INFO_KHR,
        .pNext = nullptr,
        .maxPipelineRayPayloadSize = 256,
        .maxPipelineRayHitAttributeSize = 4,
    };

    std::vector<VkPipeline> libraries;
    libraries.reserve(ret.info.pipeline_libraries.size());
    for (auto & pipeline_library : ret.info.pipeline_libraries)
        libraries.push_back(pipeline_library.get()->vk_pipeline);

    auto pipeline_library_info = VkPipelineLibraryCreateInfoKHR{
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR,
        .pNext = nullptr,
        .libraryCount = static_cast<uint32_t>(libraries.size()),
        .pLibraries = libraries.data(),
    };

    if constexpr (std::is_same_v<PipelineT, daxa_RayTracingPipeline>)
    {
        vk_ray_tracing_pipeline_create_info.pLibraryInfo = libraries.empty() ? nullptr : &pipeline_library_info;
        vk_ray_tracing_pipeline_create_info.pLibraryInterface = libraries.empty() ? nullptr : &library_interface_info;
    }
    else
    {
        heap_flags.flags |= VK_PIPELINE_CREATE_2_LIBRARY_BIT_KHR;
        vk_ray_tracing_pipeline_create_info.pLibraryInterface = &library_interface_info;
    }

    auto pipeline_result = static_cast<daxa_Result>(ret.device->vkCreateRayTracingPipelinesKHR(
        ret.device->vk_device,
        VK_NULL_HANDLE,
        VK_NULL_HANDLE,
        1u,
        &vk_ray_tracing_pipeline_create_info,
        nullptr,
        &ret.vk_pipeline));
    _DAXA_RETURN_IF_ERROR(pipeline_result, pipeline_result);

    if ((ret.device->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE && !ret.info.name.view().empty())
    {
        VkDebugUtilsObjectNameInfoEXT const name_info{
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
            .pNext = nullptr,
            .objectType = VK_OBJECT_TYPE_PIPELINE,
            .objectHandle = std::bit_cast<uint64_t>(ret.vk_pipeline),
            .pObjectName = ret.info.name.c_str(),
        };
        ret.device->vkSetDebugUtilsObjectNameEXT(ret.device->vk_device, &name_info);
    }
    ret.ref_count = 1;
    device->inc_child_refcnt();
    *out_pipeline = new ImplPipelineT{};
    **out_pipeline = std::move(ret);
    if constexpr (std::is_same_v<PipelineT, daxa_RayTracingPipeline>)
    {
        // Neither a VkPipeline handle nor an allocation address is unique after recycling.
        static std::atomic_uint64_t next_sbt_id{1};
        (*out_pipeline)->sbt_id = next_sbt_id.fetch_add(1, std::memory_order_relaxed);
    }
    (*out_pipeline)->retain_metadata();
    return DAXA_RESULT_SUCCESS;
}

auto daxa_dvc_create_ray_tracing_pipeline_library(daxa_Device device, daxa_RayTracingPipelineInfo const * info, daxa_RayTracingPipelineLibrary * out_pipeline) -> daxa_Result
{
    return daxa_dvc_create_ray_tracing_pipeline_or_library<daxa_RayTracingPipelineLibrary, daxa_ImplRayTracingPipelineLibrary>(device, info, out_pipeline);
}

auto daxa_dvc_create_ray_tracing_pipeline(daxa_Device device, daxa_RayTracingPipelineInfo const * info, daxa_RayTracingPipeline * out_pipeline) -> daxa_Result
{
    return daxa_dvc_create_ray_tracing_pipeline_or_library<daxa_RayTracingPipeline, daxa_ImplRayTracingPipeline>(device, info, out_pipeline);
}

static auto get_shader_group_handles(ImplRayTracingPipeline const * pipeline, void * out_blob, u32 first_group, i32 group_count) -> daxa_Result
{
    auto const group_total = pipeline->shader_groups.size();
    if (first_group >= group_total || group_count < -1 || group_count == 0 ||
        (group_count > 0 && static_cast<u32>(group_count) > group_total - first_group))
        return DAXA_RESULT_RANGE_OUT_OF_BOUNDS;

    auto * device = pipeline->device;
    auto const count = group_count == -1 ? static_cast<u32>(group_total - first_group) : static_cast<u32>(group_count);
    usize const handle_size = device->properties.ray_tracing_pipeline_properties.value.shader_group_handle_size;
    return static_cast<daxa_Result>(device->vkGetRayTracingShaderGroupHandlesKHR(
        device->vk_device, pipeline->vk_pipeline, first_group, count, handle_size * count, out_blob));
}

auto daxa_ray_tracing_pipeline_get_shader_group_handles(daxa_RayTracingPipeline pipeline, void * out_blob, u32 first_group, i32 group_count) -> daxa_Result
{
    return get_shader_group_handles(pipeline, out_blob, first_group, group_count);
}

auto daxa_ray_tracing_pipeline_library_get_shader_group_handles(daxa_RayTracingPipelineLibrary pipeline, void * out_blob, u32 first_group, i32 group_count) -> daxa_Result
{
    return get_shader_group_handles(pipeline, out_blob, first_group, group_count);
}

auto daxa_ray_tracing_pipeline_inc_refcnt(daxa_RayTracingPipeline self) -> u64
{
    return self->inc_refcnt();
}

auto daxa_ray_tracing_pipeline_dec_refcnt(daxa_RayTracingPipeline self) -> u64
{
    return self->dec_refcnt(
        &ImplPipeline::zero_ref_callback<std::remove_pointer_t<decltype(self)>>,
        self->device->instance);
}

auto daxa_ray_tracing_pipeline_library_inc_refcnt(daxa_RayTracingPipelineLibrary self) -> u64
{
    return self->inc_refcnt();
}

auto daxa_ray_tracing_pipeline_library_dec_refcnt(daxa_RayTracingPipelineLibrary self) -> u64
{
    return self->dec_refcnt(
        &ImplPipeline::zero_ref_callback<std::remove_pointer_t<decltype(self)>>,
        self->device->instance);
}

// --- End API Functions ---

// --- Begin Internals ---

void ImplRayTracingPipeline::retain_metadata()
{
    // PipelineManager releases the temporary stage arrays and SPIR-V after creation.
    // Retain the descriptions, not a second copy of every compiled module.
    auto const stages = std::array{&info.ray_gen_shaders, &info.intersection_shaders, &info.any_hit_shaders,
                                   &info.callable_shaders, &info.closest_hit_shaders, &info.miss_hit_shaders};
    usize count = 0;
    for (auto const * stage : stages)
        count += stage->size();
    shaders.reserve(count);
    for (auto * stage : stages)
    {
        auto const start = shaders.size();
        for (auto shader : *stage)
        {
            shader.byte_code = nullptr;
            shader.byte_code_size = 0;
            shaders.push_back(shader);
        }
        *stage = stage->empty() ? Span<ShaderInfo const>{} : Span<ShaderInfo const>{shaders.data() + start, stage->size()};
    }
    for (auto const & group : info.shader_groups)
        shader_groups.push_back(group);
    for (auto const & library : info.pipeline_libraries)
        libraries.push_back(library);
    info.shader_groups = shader_groups;
    info.pipeline_libraries = libraries;
}

template <typename Pipeline>
void ImplPipeline::zero_ref_callback(ImplHandle const * handle)
{
    // Deleting through the non-virtual ImplPipeline base would leak owned stage and group data.
    auto const * self = static_cast<Pipeline const *>(handle);
    {
        // The lock must be released before dropping the device reference:
        // destroying the device collects garbage, which locks zombies_mtx again.
        std::unique_lock const lock{self->device->zombies_mtx};
        u64 const submit_timeline_value = self->device->global_submit_timeline.load(std::memory_order::relaxed);
        self->device->pipeline_zombies.emplace_front(
            submit_timeline_value,
            PipelineZombie{
                .vk_pipeline = self->vk_pipeline,
                .shader_objects = self->shader_objects,
            });
    }
    self->device->dec_child_refcnt(
        daxa_ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

// --- End Internals ---
