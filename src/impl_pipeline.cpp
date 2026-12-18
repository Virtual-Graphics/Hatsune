#include "impl_core.hpp"
#include "impl_managed_ptr.hpp"

#include "impl_device.hpp"
#include "impl_pipeline.hpp"
#include "sbt_layout.hpp"
#include "impl_instance.hpp"

#include <atomic>

static auto create_shader_object(ImplDevice * device, ShaderInfo & shader, VkShaderStageFlagBits stage, VkShaderStageFlags next,
                                 SmallString const & name, VkShaderEXT & out, VkShaderCreateFlagsEXT flags = {}) -> BackendResult
{
    if (shader.required_subgroup_size.has_value() && !(device->properties.required_subgroup_size_stages & stage))
        return BackendResult::ERROR_FEATURE_NOT_PRESENT;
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
        return static_cast<BackendResult>(result);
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
    return BackendResult::SUCCESS;
}

static auto valid_push_data_size(u32 size) -> bool
{
    return size <= hatsune::MAX_PUSH_DATA_SIZE && size % 4 == 0;
}

static auto initialize_pipeline(ImplRasterPipeline & ret) -> BackendResult
{
    auto * device = ret.device;
    auto & state = ret.info;
    bool const mesh = state.mesh_shader_info.has_value();
    bool const task = state.task_shader_info.has_value();
    bool const tess = state.tesselation_control_shader_info.has_value();
    if (mesh == state.vertex_shader_info.has_value() || (task && !mesh) || (tess && mesh) ||
        tess != state.tesselation_evaluation_shader_info.has_value())
        return BackendResult::ERROR_INITIALIZATION_FAILED;
    auto const features = device->properties.implicit_features;
    if ((mesh && !(features & ImplicitFeatureFlagBits::MESH_SHADER)) ||
        (state.raster.line_raster_info.has_value() && !(features & ImplicitFeatureFlagBits::LINE_RASTERIZATION)) ||
        (state.raster.conservative_raster_info.has_value() && !(features & ImplicitFeatureFlagBits::CONSERVATIVE_RASTERIZATION)))
        return BackendResult::ERROR_FEATURE_NOT_PRESENT;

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
        auto const stage = ImplRasterPipeline::stages[i];
        auto const flags = stage == VK_SHADER_STAGE_MESH_BIT_EXT && !task ? VK_SHADER_CREATE_NO_TASK_SHADER_BIT_EXT : 0;
        auto const result = create_shader_object(device, sources[i]->value(), stage, next[i], state.name, ret.shader_objects[i], flags);
        if (result != BackendResult::SUCCESS)
        {
            for (auto shader : ret.shader_objects)
                if (shader)
                    device->vkDestroyShaderEXT(device->vk_device, shader, nullptr);
            return result;
        }
    }
    return BackendResult::SUCCESS;
}

static auto initialize_pipeline(ImplComputePipeline & ret) -> BackendResult
{
    return create_shader_object(ret.device, ret.info.shader_info, VK_SHADER_STAGE_COMPUTE_BIT, 0, ret.info.name, ret.shader_objects[0]);
}

template <std::derived_from<ImplRayTracingBase> Pipeline>
static auto initialize_pipeline(Pipeline & ret) -> BackendResult
{
    auto * device = ret.device;

    // Check if ray tracing is supported
    if ((device->properties.implicit_features & ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE) == ImplicitFeatureFlagBits::NONE)
    {
        HATSUNE_DEBUG_BREAK
        return BackendResult::INVALID_WITHOUT_ENABLING_RAY_TRACING;
    }

    // Stages are the shader modules
    std::vector<VkPipelineShaderStageCreateInfo> stages = {};
    // Shader groups are made of stages targets: [general | triangles | procedural], types: [general | closest hit + any hit + intersection]
    std::vector<VkRayTracingShaderGroupCreateInfoKHR> groups = {};

    std::vector<VkShaderModule> vk_shader_modules = {};

    defer
    {
        for (auto & vk_shader_module : vk_shader_modules)
        {
            vkDestroyShaderModule(ret.device->vk_device, vk_shader_module, nullptr);
        }
    };

    // The order defines the shader indices used by ray tracing groups and the SBT.
    auto const sources = std::array{
        std::pair{ret.info.ray_gen_shaders, VK_SHADER_STAGE_RAYGEN_BIT_KHR},
        std::pair{ret.info.intersection_shaders, VK_SHADER_STAGE_INTERSECTION_BIT_KHR},
        std::pair{ret.info.any_hit_shaders, VK_SHADER_STAGE_ANY_HIT_BIT_KHR},
        std::pair{ret.info.callable_shaders, VK_SHADER_STAGE_CALLABLE_BIT_KHR},
        std::pair{ret.info.closest_hit_shaders, VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR},
        std::pair{ret.info.miss_hit_shaders, VK_SHADER_STAGE_MISS_BIT_KHR},
    };
    usize stage_count = 0;
    for (auto const & source : sources)
        stage_count += source.first.size();
    stages.reserve(stage_count);
    vk_shader_modules.reserve(stage_count);
    std::vector<VkPipelineShaderStageRequiredSubgroupSizeCreateInfo> require_subgroup_size_vkstructs;
    // pNext pointers must stay valid until vkCreateRayTracingPipelinesKHR returns.
    require_subgroup_size_vkstructs.reserve(stage_count);

    auto create_shader_module = [&](ShaderInfo const & shader_info, VkShaderStageFlagBits shader_stage) -> BackendResult
    {
        VkShaderModule vk_shader_module = nullptr;
        VkShaderModuleCreateInfo const vk_shader_module_create_info{
            .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .pNext = nullptr,
            .flags = {},
            .codeSize = static_cast<u32>(shader_info.byte_code_size * sizeof(u32)),
            .pCode = shader_info.byte_code,
        };
        auto result = static_cast<BackendResult>(vkCreateShaderModule(ret.device->vk_device, &vk_shader_module_create_info, nullptr, &vk_shader_module));
        if (result != BackendResult::SUCCESS)
            return result;

        vk_shader_modules.push_back(vk_shader_module);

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
            .flags = shader_info.create_flags.data,
            .stage = shader_stage,
            .module = vk_shader_module,
            .pName = shader_info.entry_point.c_str(),
            .pSpecializationInfo = nullptr,
        };
        stages.push_back(vk_pipeline_shader_stage_create_info);
        return BackendResult::SUCCESS;
    };

    for (auto const & [shaders, stage] : sources)
    {
        for (auto const & shader : shaders)
        {
            auto const result = create_shader_module(shader, stage);
            if (result != BackendResult::SUCCESS)
                return result;
        }
    }

    groups.reserve(ret.info.shader_groups.size());
    for (auto const & shader_group : ret.info.shader_groups)
    {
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
        .maxPipelineRayRecursionDepth = std::min(ret.info.max_ray_recursion_depth, ret.device->properties.ray_tracing_properties.value().max_ray_recursion_depth),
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

    if constexpr (std::same_as<Pipeline, ImplRayTracingPipeline>)
    {
        vk_ray_tracing_pipeline_create_info.pLibraryInfo = libraries.empty() ? nullptr : &pipeline_library_info;
        vk_ray_tracing_pipeline_create_info.pLibraryInterface = libraries.empty() ? nullptr : &library_interface_info;
    }
    else
    {
        heap_flags.flags |= VK_PIPELINE_CREATE_2_LIBRARY_BIT_KHR;
        vk_ray_tracing_pipeline_create_info.pLibraryInterface = &library_interface_info;
    }

    auto pipeline_result = static_cast<BackendResult>(ret.device->vkCreateRayTracingPipelinesKHR(
        ret.device->vk_device,
        VK_NULL_HANDLE,
        VK_NULL_HANDLE,
        1u,
        &vk_ray_tracing_pipeline_create_info,
        nullptr,
        &ret.vk_pipeline));
    if (pipeline_result != BackendResult::SUCCESS)
        return pipeline_result;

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
    if constexpr (std::same_as<Pipeline, ImplRayTracingPipeline>)
    {
        // Neither a VkPipeline handle nor an allocation address is unique after recycling.
        static std::atomic_uint64_t next_sbt_id{1};
        ret.sbt_id = next_sbt_id.fetch_add(1, std::memory_order_relaxed);
    }
    ret.retain_metadata();
    return BackendResult::SUCCESS;
}

static auto read_shader_group_handles(ImplRayTracingBase const * pipeline, void * out_blob, u32 first_group, i32 group_count) -> BackendResult
{
    auto const group_total = pipeline->shader_groups.size();
    if (first_group >= group_total || group_count < -1 || group_count == 0 ||
        (group_count > 0 && static_cast<u32>(group_count) > group_total - first_group))
        return BackendResult::RANGE_OUT_OF_BOUNDS;

    auto * device = pipeline->device;
    auto const count = group_count == -1 ? static_cast<u32>(group_total - first_group) : static_cast<u32>(group_count);
    usize const handle_size = device->properties.ray_tracing_properties.value().shader_group_handle_size;
    return static_cast<BackendResult>(device->vkGetRayTracingShaderGroupHandlesKHR(
        device->vk_device, pipeline->vk_pipeline, first_group, count, handle_size * count, out_blob));
}

template <typename Pipeline, typename Info>
static auto create_pipeline(ImplDevice * device, Info const & info) -> Pipeline *
{
    if (!valid_push_data_size(info.push_data_size))
        check_result(BackendResult::PUSH_DATA_RANGE_EXCEEDED, "invalid pipeline push data size");
    auto pipeline = std::make_unique<Pipeline>();
    pipeline->device = device;
    pipeline->info = info;
    check_result(initialize_pipeline(*pipeline), "failed to create pipeline");
    device->inc_child_refcnt();
    return pipeline.release();
}

void ImplRayTracingBase::retain_metadata()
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
        *stage = std::span{shaders}.subspan(start, stage->size());
    }
    for (auto const & group : info.shader_groups)
        shader_groups.push_back(group);
    for (auto const & library : info.pipeline_libraries)
        libraries.push_back(library);
    info.shader_groups = shader_groups;
    info.pipeline_libraries = libraries;
}

template <typename Pipeline>
void ImplPipeline::destroy(ImplHandle const * handle)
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
        ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

auto Device::create_compute_pipeline(ComputePipelineInfo const & info) -> ComputePipeline
{
    ComputePipeline pipeline;
    pipeline.object = create_pipeline<ImplComputePipeline>(object, info);
    return pipeline;
}

auto ComputePipeline::info() const -> ComputePipelineInfo const &
{
    return object->info;
}

auto Device::create_raster_pipeline(RasterPipelineInfo const & info) -> RasterPipeline
{
    RasterPipeline pipeline;
    pipeline.object = create_pipeline<ImplRasterPipeline>(object, info);
    return pipeline;
}

auto RasterPipeline::info() const -> RasterPipelineInfo const &
{
    return object->info;
}

auto Device::create_ray_tracing_pipeline(RayTracingPipelineInfo const & info) -> RayTracingPipeline
{
    RayTracingPipeline pipeline;
    pipeline.object = create_pipeline<ImplRayTracingPipeline>(object, info);
    return pipeline;
}

auto RayTracingPipeline::info() const -> RayTracingPipelineInfo const &
{
    return object->info;
}

void RayTracingPipeline::get_shader_group_handles(void * out_blob, u32 first_group, i32 group_count) const
{
    check_result(read_shader_group_handles(object, out_blob, first_group, group_count), "failed to get shader group handles");
}

auto Device::create_ray_tracing_pipeline_library(RayTracingPipelineInfo const & info) -> RayTracingPipelineLibrary
{
    RayTracingPipelineLibrary pipeline;
    pipeline.object = create_pipeline<ImplRayTracingPipelineLibrary>(object, info);
    return pipeline;
}

auto RayTracingPipelineLibrary::info() const -> RayTracingPipelineInfo const &
{
    return object->info;
}

void RayTracingPipelineLibrary::get_shader_group_handles(void * out_blob, u32 first_group, i32 group_count) const
{
    check_result(read_shader_group_handles(object, out_blob, first_group, group_count), "failed to get shader group handles");
}

template struct hatsune::ManagedPtr<hatsune::ImplComputePipeline>;
template struct hatsune::ManagedPtr<hatsune::ImplRasterPipeline>;
template struct hatsune::ManagedPtr<hatsune::ImplRayTracingPipeline>;
template struct hatsune::ManagedPtr<hatsune::ImplRayTracingPipelineLibrary>;

namespace hatsune
{
    auto RayTracingPipeline::create_default_sbt() const -> SbtPair
    {
        auto * device = object->device;
        auto const & props = device->properties.ray_tracing_properties.value();
        auto const handle_size = props.shader_group_handle_size;
        auto const alignment = std::max(props.shader_group_handle_alignment, props.shader_group_base_alignment);
        auto layout = detail::make_sbt_layout(object->info, handle_size, props.shader_group_handle_alignment, props.shader_group_base_alignment);
        if (!layout || layout->table.raygen_region.stride > props.max_shader_group_stride)
        {
            check_result(BackendResult::ERROR_INVALID_SHADER_NV, "Invalid default shader binding table layout");
        }
        std::vector<std::byte> handles(layout->group_offsets.size() * handle_size);
        get_shader_group_handles(handles.data());

        // Align the actual address, not just the offset relative to an arbitrary allocation.
        auto const buffer_info = BufferInfo{
            .size = layout->size + alignment - 1,
            .memory_flags = MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE,
            .name = object->info.name,
        };
        BufferId buffer;
        check_result(device->create_buffer(buffer_info, buffer), "Failed to allocate the SBT");
        auto const & storage = device->hot_slot(buffer);
        auto const padding = (0ull - storage.device_address) & (alignment - 1);
        auto * mapped = static_cast<std::byte *>(storage.host_address) + padding;
        for (usize i = 0; i < layout->group_offsets.size(); ++i)
        {
            std::memcpy(mapped + layout->group_offsets[i], handles.data() + i * handle_size, handle_size);
        }
        auto const flush = vmaFlushAllocation(device->vma_allocator, device->slot(buffer).vma_allocation, padding, layout->size);
        check_result(static_cast<BackendResult>(flush), "Failed to flush the SBT");
        layout->relocate(storage.device_address + padding);
        layout->table.source_pipeline_id = object->sbt_id;
        return {.buffer = buffer, .table = layout->table};
    }

    auto RayTracingPipeline::is_sbt_current(RayTracingShaderBindingTable const & table) const -> bool
    {
        return object && table.source_pipeline_id == object->sbt_id;
    }
} // namespace hatsune
