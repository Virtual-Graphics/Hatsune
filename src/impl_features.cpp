#include "impl_core.hpp"

#include "impl_features.hpp"

#include <algorithm>

namespace hatsune
{
    auto PhysicalDeviceExtensionsStruct::initialize(VkPhysicalDevice physical_device) -> BackendResult
    {
        std::vector<VkExtensionProperties> device_extensions = {};
        uint32_t device_extension_count = {};
        auto result = static_cast<BackendResult>(vkEnumerateDeviceExtensionProperties(physical_device, nullptr, &device_extension_count, nullptr));
        if (result != BackendResult::SUCCESS)
            return result;

        device_extensions.resize(device_extension_count);
        result = static_cast<BackendResult>(vkEnumerateDeviceExtensionProperties(physical_device, nullptr, &device_extension_count, device_extensions.data()));
        if (result != BackendResult::SUCCESS)
            return result;

        for (u32 i = 0; i < device_extensions.size(); ++i)
        {
            for (u32 j = 0; j < COUNT; ++j)
            {
                if (std::strcmp(extension_names[j], device_extensions[i].extensionName) == 0)
                {
                    extensions_present[j] = true;
                    extension_name_list[extension_name_list_size++] = extension_names[j];
                }
            }
        }

        return BackendResult::SUCCESS;
    }

    void PhysicalDeviceFeaturesStruct::initialize(PhysicalDeviceExtensionsStruct const & extensions)
    {
        void * chain = {};

        physical_device_buffer_device_address_features.pNext = chain;
        physical_device_buffer_device_address_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
        chain = static_cast<void *>(&physical_device_buffer_device_address_features);

        physical_device_descriptor_indexing_features.pNext = chain;
        physical_device_descriptor_indexing_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES;
        chain = static_cast<void *>(&physical_device_descriptor_indexing_features);

        physical_device_host_query_reset_features.pNext = chain;
        physical_device_host_query_reset_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_QUERY_RESET_FEATURES;
        chain = static_cast<void *>(&physical_device_host_query_reset_features);

        physical_device_dynamic_rendering_features.pNext = chain;
        physical_device_dynamic_rendering_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES;
        chain = static_cast<void *>(&physical_device_dynamic_rendering_features);

        physical_device_synchronization2_features.pNext = chain;
        physical_device_synchronization2_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES;
        chain = static_cast<void *>(&physical_device_synchronization2_features);

        physical_device_timeline_semaphore_features.pNext = chain;
        physical_device_timeline_semaphore_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
        chain = static_cast<void *>(&physical_device_timeline_semaphore_features);

        physical_device_subgroup_size_control_features.pNext = chain;
        physical_device_subgroup_size_control_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES;
        chain = static_cast<void *>(&physical_device_subgroup_size_control_features);

        physical_device_scalar_block_layout_features.pNext = chain;
        physical_device_scalar_block_layout_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SCALAR_BLOCK_LAYOUT_FEATURES;
        chain = static_cast<void *>(&physical_device_scalar_block_layout_features);

        physical_device_variable_pointer_features.pNext = chain;
        physical_device_variable_pointer_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VARIABLE_POINTER_FEATURES;
        chain = static_cast<void *>(&physical_device_variable_pointer_features);

        if (extensions.extensions_present[extensions.physical_device_extended_dynamic_state_3_ext])
        {
            physical_device_extended_dynamic_state3_features_ext.pNext = chain;
            physical_device_extended_dynamic_state3_features_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT;
            chain = static_cast<void *>(&physical_device_extended_dynamic_state3_features_ext);
        }

        physical_device_shader_float16_int8_features.pNext = chain;
        physical_device_shader_float16_int8_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES;
        chain = static_cast<void *>(&physical_device_shader_float16_int8_features);

        physical_device_8bit_storage_features.pNext = chain;
        physical_device_8bit_storage_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_8BIT_STORAGE_FEATURES;
        chain = static_cast<void *>(&physical_device_8bit_storage_features);

        physical_device_16bit_storage_features.pNext = chain;
        physical_device_16bit_storage_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_16BIT_STORAGE_FEATURES;
        chain = static_cast<void *>(&physical_device_16bit_storage_features);

        if (extensions.extensions_present[extensions.physical_device_robustness2_ext])
        {
            physical_device_robustness2_features_ext.pNext = chain;
            physical_device_robustness2_features_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT;
            chain = static_cast<void *>(&physical_device_robustness2_features_ext);
        }

        physical_device_vulkan_memory_model_features.pNext = chain;
        physical_device_vulkan_memory_model_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_MEMORY_MODEL_FEATURES;
        chain = static_cast<void *>(&physical_device_vulkan_memory_model_features);

        physical_device_shader_atomic_int64_features.pNext = chain;
        physical_device_shader_atomic_int64_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_INT64_FEATURES;
        chain = static_cast<void *>(&physical_device_shader_atomic_int64_features);

        if (extensions.extensions_present[extensions.physical_device_shader_image_atomic_int64_ext])
        {
            physical_device_shader_image_atomic_int64_features_ext.pNext = chain;
            physical_device_shader_image_atomic_int64_features_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_IMAGE_ATOMIC_INT64_FEATURES_EXT;
            chain = static_cast<void *>(&physical_device_shader_image_atomic_int64_features_ext);
        }

        if (extensions.extensions_present[extensions.physical_device_mesh_shader_ext])
        {
            physical_device_mesh_shader_features_ext.pNext = chain;
            physical_device_mesh_shader_features_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT;
            chain = static_cast<void *>(&physical_device_mesh_shader_features_ext);
        }

        if (extensions.extensions_present[extensions.physical_device_acceleration_structure_khr])
        {
            physical_device_acceleration_structure_features_khr.pNext = chain;
            physical_device_acceleration_structure_features_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
            chain = static_cast<void *>(&physical_device_acceleration_structure_features_khr);
        }

        if (extensions.extensions_present[extensions.physical_device_ray_tracing_pipeline_khr])
        {
            physical_device_ray_tracing_pipeline_features_khr.pNext = chain;
            physical_device_ray_tracing_pipeline_features_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR;
            chain = static_cast<void *>(&physical_device_ray_tracing_pipeline_features_khr);
        }

        if (extensions.extensions_present[extensions.physical_device_ray_query_khr])
        {
            physical_device_ray_query_features_khr.pNext = chain;
            physical_device_ray_query_features_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
            chain = static_cast<void *>(&physical_device_ray_query_features_khr);
        }

        if (extensions.extensions_present[extensions.physical_device_ray_tracing_position_fetch_khr])
        {
            physical_device_ray_tracing_position_fetch_features_khr.pNext = chain;
            physical_device_ray_tracing_position_fetch_features_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_POSITION_FETCH_FEATURES_KHR;
            chain = static_cast<void *>(&physical_device_ray_tracing_position_fetch_features_khr);
        }

        if (extensions.extensions_present[extensions.physical_device_ray_tracing_invocation_reorder_nv])
        {
            physical_device_ray_tracing_invocation_reorder_features_nv.pNext = chain;
            physical_device_ray_tracing_invocation_reorder_features_nv.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_INVOCATION_REORDER_FEATURES_NV;
            chain = static_cast<void *>(&physical_device_ray_tracing_invocation_reorder_features_nv);
        }

        if (extensions.extensions_present[extensions.physical_device_shader_atomic_float_ext])
        {
            physical_device_shader_atomic_float_features_ext.pNext = chain;
            physical_device_shader_atomic_float_features_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT;
            chain = static_cast<void *>(&physical_device_shader_atomic_float_features_ext);
        }

        if (extensions.extensions_present[extensions.physical_device_shader_clock_khr])
        {
            physical_device_shader_clock_features_khr.pNext = chain;
            physical_device_shader_clock_features_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_CLOCK_FEATURES_KHR;
            chain = static_cast<void *>(&physical_device_shader_clock_features_khr);
        }

        if (extensions.extensions_present[extensions.physical_device_cooperative_vector_nv])
        {
            physical_device_cooperative_vector_features_nv.pNext = chain;
            physical_device_cooperative_vector_features_nv.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_VECTOR_FEATURES_NV;
            chain = static_cast<void *>(&physical_device_cooperative_vector_features_nv);
        }

        if (extensions.extensions_present[extensions.physical_device_host_image_copy_ext])
        {
            physical_device_host_image_copy_features_ext.pNext = chain;
            physical_device_host_image_copy_features_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_IMAGE_COPY_FEATURES_EXT;
            chain = static_cast<void *>(&physical_device_host_image_copy_features_ext);
        }

        if (extensions.extensions_present[extensions.physical_device_line_rasterization_khr])
        {
            physical_device_line_rasterization_features_khr.pNext = chain;
            physical_device_line_rasterization_features_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_KHR;
            chain = static_cast<void *>(&physical_device_line_rasterization_features_khr);
        }

        if (extensions.extensions_present[extensions.physical_device_pipeline_library_group_handles_ext])
        {
            physical_device_pipeline_library_group_handles_ext.pNext = chain;
            physical_device_pipeline_library_group_handles_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_LIBRARY_GROUP_HANDLES_FEATURES_EXT;
            chain = static_cast<void *>(&physical_device_pipeline_library_group_handles_ext);
        }

        if (extensions.extensions_present[extensions.physical_device_present_id_khr])
        {
            physical_device_present_id_features_khr.pNext = chain;
            physical_device_present_id_features_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR;
            chain = static_cast<void *>(&physical_device_present_id_features_khr);
        }

        if (extensions.extensions_present[extensions.physical_device_present_wait_khr])
        {
            physical_device_present_wait_features_khr.pNext = chain;
            physical_device_present_wait_features_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR;
            chain = static_cast<void *>(&physical_device_present_wait_features_khr);
        }

        physical_device_shader_demote_to_helper_invocation_features.pNext = chain;
        physical_device_shader_demote_to_helper_invocation_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES;
        physical_device_shader_demote_to_helper_invocation_features.shaderDemoteToHelperInvocation = true;
        chain = static_cast<void *>(&physical_device_shader_demote_to_helper_invocation_features);

        conservative_rasterization = extensions.extensions_present[extensions.physical_device_conservative_rasterization_ext];
        swapchain = extensions.extensions_present[extensions.physical_device_swapchain_khr];
        calibrated_timestamps = extensions.extensions_present[extensions.physical_device_calibrated_timestamps_khr] ||
                                extensions.extensions_present[extensions.physical_device_calibrated_timestamps_ext];

        if (extensions.extensions_present[extensions.descriptor_heap_ext])
        {
            descriptor_heap = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_HEAP_FEATURES_EXT, .pNext = chain};
            chain = &descriptor_heap;
        }
        if (extensions.extensions_present[extensions.shader_object_ext])
        {
            shader_object = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_OBJECT_FEATURES_EXT, .pNext = chain};
            chain = &shader_object;
        }
        shader_draw_parameters = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETERS_FEATURES, .pNext = chain};
        chain = &shader_draw_parameters;
        physical_device_features_2.pNext = chain;
        physical_device_features_2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    }

    // === Required Features ===

    struct RequiredFeature
    {
        u64 offset = {};
        MissingRequiredVkFeature problem = {};
    };

    constexpr static std::array REQUIRED_FEATURES = std::array{
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, descriptor_heap.descriptorHeap), MissingRequiredVkFeature::DESCRIPTOR_HEAP},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, shader_object.shaderObject), MissingRequiredVkFeature::SHADER_OBJECT},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, shader_draw_parameters.shaderDrawParameters), MissingRequiredVkFeature::SHADER_DRAW_PARAMETERS},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.shaderStorageImageMultisample), MissingRequiredVkFeature::SHADER_STORAGE_IMAGE_MULTISAMPLE},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.imageCubeArray), MissingRequiredVkFeature::IMAGE_CUBE_ARRAY},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.independentBlend), MissingRequiredVkFeature::INDEPENDENT_BLEND},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.tessellationShader), MissingRequiredVkFeature::TESSELLATION_SHADER},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.multiDrawIndirect), MissingRequiredVkFeature::MULTI_DRAW_INDIRECT},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.depthClamp), MissingRequiredVkFeature::DEPTH_CLAMP},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.fillModeNonSolid), MissingRequiredVkFeature::FILL_MODE_NON_SOLID},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.wideLines), MissingRequiredVkFeature::WIDE_LINES},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.samplerAnisotropy), MissingRequiredVkFeature::SAMPLER_ANISOTROPY},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.fragmentStoresAndAtomics), MissingRequiredVkFeature::FRAGMENT_STORES_AND_ATOMICS},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.shaderStorageImageReadWithoutFormat), MissingRequiredVkFeature::SHADER_STORAGE_IMAGE_READ_WITHOUT_FORMAT},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.shaderStorageImageWriteWithoutFormat), MissingRequiredVkFeature::SHADER_STORAGE_IMAGE_WRITE_WITHOUT_FORMAT},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.shaderInt64), MissingRequiredVkFeature::SHADER_INT64},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.shaderImageGatherExtended), MissingRequiredVkFeature::IMAGE_GATHER_EXTENDED}, // Slang constantly adds this SPIRV feature.
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_variable_pointer_features.variablePointersStorageBuffer), MissingRequiredVkFeature::VARIABLE_POINTERS_STORAGE_BUFFER},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_variable_pointer_features.variablePointers), MissingRequiredVkFeature::VARIABLE_POINTERS},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_buffer_device_address_features.bufferDeviceAddress), MissingRequiredVkFeature::BUFFER_DEVICE_ADDRESS},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_descriptor_indexing_features.shaderSampledImageArrayNonUniformIndexing), MissingRequiredVkFeature::SHADER_SAMPLED_IMAGE_ARRAY_NON_UNIFORM_INDEXING},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_descriptor_indexing_features.shaderStorageBufferArrayNonUniformIndexing), MissingRequiredVkFeature::SHADER_STORAGE_BUFFER_ARRAY_NON_UNIFORM_INDEXING},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_descriptor_indexing_features.shaderStorageImageArrayNonUniformIndexing), MissingRequiredVkFeature::SHADER_STORAGE_IMAGE_ARRAY_NON_UNIFORM_INDEXING},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_descriptor_indexing_features.runtimeDescriptorArray), MissingRequiredVkFeature::RUNTIME_DESCRIPTOR_ARRAY},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_host_query_reset_features.hostQueryReset), MissingRequiredVkFeature::HOST_QUERY_RESET},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_dynamic_rendering_features.dynamicRendering), MissingRequiredVkFeature::DYNAMIC_RENDERING},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_synchronization2_features.synchronization2), MissingRequiredVkFeature::SYNCHRONIZATION2},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_timeline_semaphore_features.timelineSemaphore), MissingRequiredVkFeature::TIMELINE_SEMAPHORE},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_subgroup_size_control_features.subgroupSizeControl), MissingRequiredVkFeature::SUBGROUP_SIZE_CONTROL},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_subgroup_size_control_features.computeFullSubgroups), MissingRequiredVkFeature::COMPUTE_FULL_SUBGROUPS},
        RequiredFeature{offsetof(PhysicalDeviceFeaturesStruct, physical_device_scalar_block_layout_features.scalarBlockLayout), MissingRequiredVkFeature::SCALAR_BLOCK_LAYOUT},
    };

    // === Implicit Features ===

    struct ImplicitFeature
    {
        // List ALL REQUIRED feature offset for this hatsune feature to work.
        // It is ok if feature booleans are listed multiple times by different hatsune features.
        std::span<u64 const> vk_feature_offsets = {};
        ImplicitFeatureFlags flag = {};
    };

    constexpr static std::array MESH_SHADER_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_mesh_shader_features_ext.meshShader),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_mesh_shader_features_ext.taskShader),
    };

    constexpr static std::array ACCELERATION_STRUCTURE_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructure),
    };

    constexpr static std::array RAY_QUERY_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructure),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_query_features_khr.rayQuery),
    };

    constexpr static std::array RAY_TRACING_PIPELINE_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructure),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_tracing_pipeline_features_khr.rayTracingPipeline),
    };

    constexpr static std::array TRACE_RAYS_INDIRECT_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructure),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_tracing_pipeline_features_khr.rayTracingPipeline),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_tracing_pipeline_features_khr.rayTracingPipelineTraceRaysIndirect),
    };

    constexpr static std::array RAY_TRAVERSAL_PRIMITIVE_CULLING_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructure),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_tracing_pipeline_features_khr.rayTracingPipeline),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_tracing_pipeline_features_khr.rayTraversalPrimitiveCulling),
    };

    constexpr static std::array RAY_TRACING_INVOCATION_REORDER_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructure),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_query_features_khr.rayQuery),

        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_tracing_invocation_reorder_features_nv.rayTracingInvocationReorder),
    };

    constexpr static std::array RAY_TRACING_POSITION_FETCH_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructure),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_query_features_khr.rayQuery),

        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_tracing_position_fetch_features_khr.rayTracingPositionFetch),
    };

    constexpr static std::array CONSERVATIVE_RASTERIZATION_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, conservative_rasterization),
    };

    constexpr static std::array SHADER_ATOMIC_INT64_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_atomic_int64_features.shaderBufferInt64Atomics),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_atomic_int64_features.shaderSharedInt64Atomics),
    };

    constexpr static std::array IMAGE_ATOMIC64_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_image_atomic_int64_features_ext.shaderImageInt64Atomics),
    };

    constexpr static std::array SHADER_FLOAT16_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_float16_int8_features.shaderFloat16),
    };

    constexpr static std::array SHADER_INT8_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_float16_int8_features.shaderInt8),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_8bit_storage_features.storageBuffer8BitAccess),
        // offsetof(PhysicalDeviceFeaturesStruct, physical_device_8bit_storage_features.uniformAndStorageBuffer8BitAccess),
        // offsetof(PhysicalDeviceFeaturesStruct, physical_device_8bit_storage_features.storagePushConstant8),
    };

    constexpr static std::array DYNAMIC_STATE_3_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_extended_dynamic_state3_features_ext.extendedDynamicState3RasterizationSamples),
    };

    constexpr static std::array SHADER_ATOMIC_FLOAT_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_atomic_float_features_ext.shaderBufferFloat32Atomics),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_atomic_float_features_ext.shaderBufferFloat32AtomicAdd),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_atomic_float_features_ext.shaderSharedFloat32Atomics),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_atomic_float_features_ext.shaderSharedFloat32AtomicAdd),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_atomic_float_features_ext.shaderImageFloat32Atomics),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_atomic_float_features_ext.shaderImageFloat32AtomicAdd),
    };

    constexpr static std::array SWAPCHAIN_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, swapchain),
    };

    constexpr static std::array SHADER_INT16_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.shaderInt16),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_16bit_storage_features.storageBuffer16BitAccess),
        // offsetof(PhysicalDeviceFeaturesStruct, physical_device_16bit_storage_features.uniformAndStorageBuffer16BitAccess),
        // offsetof(PhysicalDeviceFeaturesStruct, physical_device_16bit_storage_features.storagePushConstant16),
    };

    constexpr static std::array SHADER_CLOCK_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_clock_features_khr.shaderSubgroupClock),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_shader_clock_features_khr.shaderDeviceClock),
    };

    constexpr static std::array HOST_IMAGE_COPY_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_host_image_copy_features_ext.hostImageCopy),
    };
    constexpr static std::array LINE_RASTERIZATION_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_line_rasterization_features_khr.rectangularLines),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_line_rasterization_features_khr.bresenhamLines),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_line_rasterization_features_khr.smoothLines),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_line_rasterization_features_khr.stippledRectangularLines),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_line_rasterization_features_khr.stippledBresenhamLines),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_line_rasterization_features_khr.stippledSmoothLines),
    };

    constexpr static std::array PRESENT_WAIT_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_present_id_features_khr.presentId),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_present_wait_features_khr.presentWait),
    };

    constexpr static std::array CALIBRATED_TIMESTAMPS_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, calibrated_timestamps),
    };

    constexpr static std::array COOPERATIVE_VECTOR_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_cooperative_vector_features_nv.cooperativeVector),
    };

    constexpr static std::array IMPLICIT_FEATURES = std::array{
        ImplicitFeature{MESH_SHADER_VK_FEATURES, ImplicitFeatureFlagBits::MESH_SHADER},
        ImplicitFeature{ACCELERATION_STRUCTURE_VK_FEATURES, ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE},
        ImplicitFeature{RAY_QUERY_VK_FEATURES, ImplicitFeatureFlagBits::RAY_QUERY},
        ImplicitFeature{RAY_TRACING_PIPELINE_VK_FEATURES, ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE},
        ImplicitFeature{TRACE_RAYS_INDIRECT_VK_FEATURES, ImplicitFeatureFlagBits::TRACE_RAYS_INDIRECT},
        ImplicitFeature{RAY_TRAVERSAL_PRIMITIVE_CULLING_VK_FEATURES, ImplicitFeatureFlagBits::RAY_TRAVERSAL_PRIMITIVE_CULLING},
        ImplicitFeature{RAY_TRACING_INVOCATION_REORDER_VK_FEATURES, ImplicitFeatureFlagBits::RAY_TRACING_INVOCATION_REORDER},
        ImplicitFeature{RAY_TRACING_POSITION_FETCH_VK_FEATURES, ImplicitFeatureFlagBits::RAY_TRACING_POSITION_FETCH},
        ImplicitFeature{CONSERVATIVE_RASTERIZATION_VK_FEATURES, ImplicitFeatureFlagBits::CONSERVATIVE_RASTERIZATION},
        ImplicitFeature{SHADER_ATOMIC_INT64_VK_FEATURES, ImplicitFeatureFlagBits::SHADER_ATOMIC_INT64},
        ImplicitFeature{IMAGE_ATOMIC64_VK_FEATURES, ImplicitFeatureFlagBits::IMAGE_ATOMIC64},
        ImplicitFeature{SHADER_FLOAT16_VK_FEATURES, ImplicitFeatureFlagBits::SHADER_FLOAT16},
        ImplicitFeature{SHADER_INT8_VK_FEATURES, ImplicitFeatureFlagBits::SHADER_INT8},
        ImplicitFeature{DYNAMIC_STATE_3_VK_FEATURES, ImplicitFeatureFlagBits::DYNAMIC_STATE_3},
        ImplicitFeature{SHADER_ATOMIC_FLOAT_VK_FEATURES, ImplicitFeatureFlagBits::SHADER_ATOMIC_FLOAT},
        ImplicitFeature{SWAPCHAIN_VK_FEATURES, ImplicitFeatureFlagBits::SWAPCHAIN},
        ImplicitFeature{SHADER_INT16_VK_FEATURES, ImplicitFeatureFlagBits::SHADER_INT16},
        ImplicitFeature{SHADER_CLOCK_VK_FEATURES, ImplicitFeatureFlagBits::SHADER_CLOCK},
        ImplicitFeature{HOST_IMAGE_COPY_VK_FEATURES, ImplicitFeatureFlagBits::HOST_IMAGE_COPY},
        ImplicitFeature{LINE_RASTERIZATION_VK_FEATURES, ImplicitFeatureFlagBits::LINE_RASTERIZATION},
        ImplicitFeature{PRESENT_WAIT_VK_FEATURES, ImplicitFeatureFlagBits::PRESENT_WAIT},
        ImplicitFeature{CALIBRATED_TIMESTAMPS_VK_FEATURES, ImplicitFeatureFlagBits::CALIBRATED_TIMESTAMPS},
        ImplicitFeature{COOPERATIVE_VECTOR_VK_FEATURES, ImplicitFeatureFlagBits::COOPERATIVE_VECTOR},
    };

    // === Explicit Features ===

    struct ExplicitFeature
    {
        // List ALL REQUIRED feature offset for this hatsune feature to work.
        // It is ok if feature booleans are listed multiple times by different hatsune features.
        std::span<u64 const> vk_feature_offsets = {};
        ExplicitFeatureFlags flag = {};
    };

    constexpr static std::array PHYSICAL_DEVICE_ROBUSTNESS_2_EXT_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_robustness2_features_ext.robustBufferAccess2),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_robustness2_features_ext.robustImageAccess2),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_features_2.features.robustBufferAccess),
    };

    constexpr static std::array PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_CAPTURE_REPLAY_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_buffer_device_address_features.bufferDeviceAddressCaptureReplay),
    };

    constexpr static std::array PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_CAPTURE_REPLAY_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructureCaptureReplay),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_acceleration_structure_features_khr.accelerationStructure),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_ray_query_features_khr.rayQuery),
    };

    constexpr static std::array PHYSICAL_DEVICE_VK_MEMORY_MODEL_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_vulkan_memory_model_features.vulkanMemoryModel),
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_vulkan_memory_model_features.vulkanMemoryModelDeviceScope),
    };

    constexpr static std::array PHYSICAL_DEVICE_PIPELINE_LIBRARY_GROUP_HANDLES_VK_FEATURES = std::array{
        offsetof(PhysicalDeviceFeaturesStruct, physical_device_pipeline_library_group_handles_ext.pipelineLibraryGroupHandles),
    };

    constexpr static std::array EXPLICIT_FEATURES = std::array{
        ExplicitFeature{PHYSICAL_DEVICE_ROBUSTNESS_2_EXT_VK_FEATURES, ExplicitFeatureFlagBits::ROBUSTNESS_2},
        ExplicitFeature{PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_CAPTURE_REPLAY_VK_FEATURES, ExplicitFeatureFlagBits::BUFFER_DEVICE_ADDRESS_CAPTURE_REPLAY},
        ExplicitFeature{PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_CAPTURE_REPLAY_VK_FEATURES, ExplicitFeatureFlagBits::ACCELERATION_STRUCTURE_CAPTURE_REPLAY},
        ExplicitFeature{PHYSICAL_DEVICE_VK_MEMORY_MODEL_VK_FEATURES, ExplicitFeatureFlagBits::VK_MEMORY_MODEL},
        ExplicitFeature{PHYSICAL_DEVICE_PIPELINE_LIBRARY_GROUP_HANDLES_VK_FEATURES, ExplicitFeatureFlagBits::PIPELINE_LIBRARY_GROUP_HANDLES},
    };

    // === Feature Processing ===

    auto create_feature_flags(PhysicalDeviceFeaturesStruct const & physical_device_features) -> std::pair<ImplicitFeatureFlags, ExplicitFeatureFlags>
    {
        ImplicitFeatureFlags implicit_flags = {};
        ExplicitFeatureFlags explicit_flags = {};
        std::byte const * address = reinterpret_cast<std::byte const *>(&physical_device_features);
        for (auto const & feature : IMPLICIT_FEATURES)
        {
            bool all_set = true;
            for (auto const & offset : feature.vk_feature_offsets)
            {
                VkBool32 value = *reinterpret_cast<VkBool32 const *>(address + offset);
                all_set = all_set && (value == VK_TRUE);
            }
            if (all_set)
            {
                implicit_flags |= feature.flag;
            }
        }
        for (auto const & feature : EXPLICIT_FEATURES)
        {
            bool all_set = true;
            for (auto const & offset : feature.vk_feature_offsets)
            {
                VkBool32 value = *reinterpret_cast<VkBool32 const *>(address + offset);
                all_set = all_set && (value == VK_TRUE);
            }
            if (all_set)
            {
                explicit_flags |= feature.flag;
            }
        }
        return {implicit_flags, explicit_flags};
    }

    auto create_problem_flags(PhysicalDeviceFeaturesStruct const & physical_device_features) -> MissingRequiredVkFeature
    {
        MissingRequiredVkFeature problems = {};
        std::byte const * address = reinterpret_cast<std::byte const *>(&physical_device_features);
        for (auto const & feature : REQUIRED_FEATURES)
        {
            VkBool32 value = *reinterpret_cast<VkBool32 const *>(address + feature.offset);
            if (!value)
            {
                problems = feature.problem;
                break;
            }
        }
        return problems;
    }

    void fill_create_features(
        PhysicalDeviceFeaturesStruct & device_create_features,
        ImplicitFeatureFlags implicit_feature_flags,
        ExplicitFeatureFlags explicit_feature_flags)
    {
        std::byte * const address = reinterpret_cast<std::byte *>(&device_create_features);
        for (auto const & feature : REQUIRED_FEATURES)
        {
            VkBool32 & value = *reinterpret_cast<VkBool32 *>(address + feature.offset);
            value = VK_TRUE;
        }
        for (auto const & feature : IMPLICIT_FEATURES)
        {
            if (feature.flag & implicit_feature_flags)
            {
                for (auto const & offset : feature.vk_feature_offsets)
                {
                    VkBool32 & value = *reinterpret_cast<VkBool32 *>(address + offset);
                    value = VK_TRUE;
                }
            }
        }
        for (auto const & feature : EXPLICIT_FEATURES)
        {
            if (feature.flag & explicit_feature_flags)
            {
                for (auto const & offset : feature.vk_feature_offsets)
                {
                    VkBool32 & value = *reinterpret_cast<VkBool32 *>(address + offset);
                    value = VK_TRUE;
                }
            }
        }
    }

    void DevicePropertiesStruct::initialize(ImplicitFeatureFlags implicit_features)
    {
        void * chain = {};

        if (implicit_features & ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE)
        {
            physical_device_ray_tracing_pipeline_properties_khr.pNext = chain;
            physical_device_ray_tracing_pipeline_properties_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR;
            chain = static_cast<void *>(&physical_device_ray_tracing_pipeline_properties_khr);
        }

        if (implicit_features & ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE)
        {
            physical_device_acceleration_structure_properties_khr.pNext = chain;
            physical_device_acceleration_structure_properties_khr.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR;
            chain = static_cast<void *>(&physical_device_acceleration_structure_properties_khr);
        }

        if (implicit_features & ImplicitFeatureFlagBits::RAY_TRACING_INVOCATION_REORDER)
        {
            physical_device_ray_tracing_invocation_reorder_properties_nv.pNext = chain;
            physical_device_ray_tracing_invocation_reorder_properties_nv.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_INVOCATION_REORDER_PROPERTIES_NV;
            chain = static_cast<void *>(&physical_device_ray_tracing_invocation_reorder_properties_nv);
        }

        if (implicit_features & ImplicitFeatureFlagBits::MESH_SHADER)
        {
            physical_device_mesh_shader_properties_ext.pNext = chain;
            physical_device_mesh_shader_properties_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_PROPERTIES_EXT;
            chain = static_cast<void *>(&physical_device_mesh_shader_properties_ext);
        }

        if (implicit_features & ImplicitFeatureFlagBits::HOST_IMAGE_COPY)
        {
            physical_device_host_image_copy_properties_ext.pNext = chain;
            physical_device_host_image_copy_properties_ext.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_IMAGE_COPY_PROPERTIES_EXT;
            chain = static_cast<void *>(&physical_device_host_image_copy_properties_ext);
        }

        physical_device_subgroup_size_control_properties.pNext = chain;
        physical_device_subgroup_size_control_properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES;
        chain = static_cast<void *>(&physical_device_subgroup_size_control_properties);

        physical_device_properties_2.pNext = chain;
        physical_device_properties_2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    }

    auto query_device_properties(PhysicalDeviceFeaturesStruct const & features, VkPhysicalDevice physical_device) -> DeviceProperties
    {
        DeviceProperties out{};
        auto flags = create_feature_flags(features);
        out.implicit_features = flags.first;
        out.explicit_features = flags.second;

        out.missing_required_feature = create_problem_flags(features);

        DevicePropertiesStruct properties_struct = {};
        properties_struct.initialize(out.implicit_features);

        vkGetPhysicalDeviceProperties2(physical_device, &properties_struct.physical_device_properties_2);

        auto const & base = properties_struct.physical_device_properties_2.properties;
        out.vulkan_api_version = base.apiVersion;
        out.driver_version = base.driverVersion;
        out.vendor_id = base.vendorID;
        out.device_id = base.deviceID;
        out.device_type = static_cast<DeviceType>(base.deviceType);
        std::ranges::copy(base.deviceName, out.device_name);
        std::ranges::copy(base.pipelineCacheUUID, out.pipeline_cache_uuid);
        if (out.vulkan_api_version < VK_API_VERSION_1_4)
            out.missing_required_feature = MissingRequiredVkFeature::VULKAN_1_4;

        auto const & limits = base.limits;
        out.limits = DeviceLimits{
            .max_image_dimension1d = limits.maxImageDimension1D,
            .max_image_dimension2d = limits.maxImageDimension2D,
            .max_image_dimension3d = limits.maxImageDimension3D,
            .max_image_dimension_cube = limits.maxImageDimensionCube,
            .max_image_array_layers = limits.maxImageArrayLayers,
            .max_texel_buffer_elements = limits.maxTexelBufferElements,
            .max_uniform_buffer_range = limits.maxUniformBufferRange,
            .max_storage_buffer_range = limits.maxStorageBufferRange,
            .max_push_constants_size = limits.maxPushConstantsSize,
            .max_memory_allocation_count = limits.maxMemoryAllocationCount,
            .max_sampler_allocation_count = limits.maxSamplerAllocationCount,
            .buffer_image_granularity = limits.bufferImageGranularity,
            .sparse_address_space_size = limits.sparseAddressSpaceSize,
            .max_bound_descriptor_sets = limits.maxBoundDescriptorSets,
            .max_per_stage_descriptor_samplers = limits.maxPerStageDescriptorSamplers,
            .max_per_stage_descriptor_uniform_buffers = limits.maxPerStageDescriptorUniformBuffers,
            .max_per_stage_descriptor_storage_buffers = limits.maxPerStageDescriptorStorageBuffers,
            .max_per_stage_descriptor_sampled_images = limits.maxPerStageDescriptorSampledImages,
            .max_per_stage_descriptor_storage_images = limits.maxPerStageDescriptorStorageImages,
            .max_per_stage_descriptor_input_attachments = limits.maxPerStageDescriptorInputAttachments,
            .max_per_stage_resources = limits.maxPerStageResources,
            .max_descriptor_set_samplers = limits.maxDescriptorSetSamplers,
            .max_descriptor_set_uniform_buffers = limits.maxDescriptorSetUniformBuffers,
            .max_descriptor_set_uniform_buffers_dynamic = limits.maxDescriptorSetUniformBuffersDynamic,
            .max_descriptor_set_storage_buffers = limits.maxDescriptorSetStorageBuffers,
            .max_descriptor_set_storage_buffers_dynamic = limits.maxDescriptorSetStorageBuffersDynamic,
            .max_descriptor_set_sampled_images = limits.maxDescriptorSetSampledImages,
            .max_descriptor_set_storage_images = limits.maxDescriptorSetStorageImages,
            .max_descriptor_set_input_attachments = limits.maxDescriptorSetInputAttachments,
            .max_vertex_input_attributes = limits.maxVertexInputAttributes,
            .max_vertex_input_bindings = limits.maxVertexInputBindings,
            .max_vertex_input_attribute_offset = limits.maxVertexInputAttributeOffset,
            .max_vertex_input_binding_stride = limits.maxVertexInputBindingStride,
            .max_vertex_output_components = limits.maxVertexOutputComponents,
            .max_tessellation_generation_level = limits.maxTessellationGenerationLevel,
            .max_tessellation_patch_size = limits.maxTessellationPatchSize,
            .max_tessellation_control_per_vertex_input_components = limits.maxTessellationControlPerVertexInputComponents,
            .max_tessellation_control_per_vertex_output_components = limits.maxTessellationControlPerVertexOutputComponents,
            .max_tessellation_control_per_patch_output_components = limits.maxTessellationControlPerPatchOutputComponents,
            .max_tessellation_control_total_output_components = limits.maxTessellationControlTotalOutputComponents,
            .max_tessellation_evaluation_input_components = limits.maxTessellationEvaluationInputComponents,
            .max_tessellation_evaluation_output_components = limits.maxTessellationEvaluationOutputComponents,
            .max_geometry_shader_invocations = limits.maxGeometryShaderInvocations,
            .max_geometry_input_components = limits.maxGeometryInputComponents,
            .max_geometry_output_components = limits.maxGeometryOutputComponents,
            .max_geometry_output_vertices = limits.maxGeometryOutputVertices,
            .max_geometry_total_output_components = limits.maxGeometryTotalOutputComponents,
            .max_fragment_input_components = limits.maxFragmentInputComponents,
            .max_fragment_output_attachments = limits.maxFragmentOutputAttachments,
            .max_fragment_dual_src_attachments = limits.maxFragmentDualSrcAttachments,
            .max_fragment_combined_output_resources = limits.maxFragmentCombinedOutputResources,
            .max_compute_shared_memory_size = limits.maxComputeSharedMemorySize,
            .max_compute_work_group_count = {limits.maxComputeWorkGroupCount[0], limits.maxComputeWorkGroupCount[1], limits.maxComputeWorkGroupCount[2]},
            .max_compute_work_group_invocations = limits.maxComputeWorkGroupInvocations,
            .max_compute_work_group_size = {limits.maxComputeWorkGroupSize[0], limits.maxComputeWorkGroupSize[1], limits.maxComputeWorkGroupSize[2]},
            .sub_pixel_precision_bits = limits.subPixelPrecisionBits,
            .sub_texel_precision_bits = limits.subTexelPrecisionBits,
            .mipmap_precision_bits = limits.mipmapPrecisionBits,
            .max_draw_indexed_index_value = limits.maxDrawIndexedIndexValue,
            .max_draw_indirect_count = limits.maxDrawIndirectCount,
            .max_sampler_lod_bias = limits.maxSamplerLodBias,
            .max_sampler_anisotropy = limits.maxSamplerAnisotropy,
            .max_viewports = limits.maxViewports,
            .max_viewport_dimensions = {limits.maxViewportDimensions[0], limits.maxViewportDimensions[1]},
            .viewport_bounds_range = {limits.viewportBoundsRange[0], limits.viewportBoundsRange[1]},
            .viewport_sub_pixel_bits = limits.viewportSubPixelBits,
            .min_memory_map_alignment = limits.minMemoryMapAlignment,
            .min_texel_buffer_offset_alignment = limits.minTexelBufferOffsetAlignment,
            .min_uniform_buffer_offset_alignment = limits.minUniformBufferOffsetAlignment,
            .min_storage_buffer_offset_alignment = limits.minStorageBufferOffsetAlignment,
            .min_texel_offset = limits.minTexelOffset,
            .max_texel_offset = limits.maxTexelOffset,
            .min_texel_gather_offset = limits.minTexelGatherOffset,
            .max_texel_gather_offset = limits.maxTexelGatherOffset,
            .min_interpolation_offset = limits.minInterpolationOffset,
            .max_interpolation_offset = limits.maxInterpolationOffset,
            .sub_pixel_interpolation_offset_bits = limits.subPixelInterpolationOffsetBits,
            .max_framebuffer_width = limits.maxFramebufferWidth,
            .max_framebuffer_height = limits.maxFramebufferHeight,
            .max_framebuffer_layers = limits.maxFramebufferLayers,
            .framebuffer_color_sample_counts = limits.framebufferColorSampleCounts,
            .framebuffer_depth_sample_counts = limits.framebufferDepthSampleCounts,
            .framebuffer_stencil_sample_counts = limits.framebufferStencilSampleCounts,
            .framebuffer_no_attachments_sample_counts = limits.framebufferNoAttachmentsSampleCounts,
            .max_color_attachments = limits.maxColorAttachments,
            .sampled_image_color_sample_counts = limits.sampledImageColorSampleCounts,
            .sampled_image_integer_sample_counts = limits.sampledImageIntegerSampleCounts,
            .sampled_image_depth_sample_counts = limits.sampledImageDepthSampleCounts,
            .sampled_image_stencil_sample_counts = limits.sampledImageStencilSampleCounts,
            .storage_image_sample_counts = limits.storageImageSampleCounts,
            .max_sample_mask_words = limits.maxSampleMaskWords,
            .timestamp_compute_and_graphics = limits.timestampComputeAndGraphics,
            .timestamp_period = limits.timestampPeriod,
            .max_clip_distances = limits.maxClipDistances,
            .max_cull_distances = limits.maxCullDistances,
            .max_combined_clip_and_cull_distances = limits.maxCombinedClipAndCullDistances,
            .discrete_queue_priorities = limits.discreteQueuePriorities,
            .point_size_range = {limits.pointSizeRange[0], limits.pointSizeRange[1]},
            .line_width_range = {limits.lineWidthRange[0], limits.lineWidthRange[1]},
            .point_size_granularity = limits.pointSizeGranularity,
            .line_width_granularity = limits.lineWidthGranularity,
            .strict_lines = limits.strictLines,
            .standard_sample_locations = limits.standardSampleLocations,
            .optimal_buffer_copy_offset_alignment = limits.optimalBufferCopyOffsetAlignment,
            .optimal_buffer_copy_row_pitch_alignment = limits.optimalBufferCopyRowPitchAlignment,
            .non_coherent_atom_size = limits.nonCoherentAtomSize,
        };

        if (out.implicit_features & ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE)
        {
            auto const & vk = properties_struct.physical_device_ray_tracing_pipeline_properties_khr;
            out.ray_tracing_properties = RayTracingPipelineProperties{
                .shader_group_handle_size = vk.shaderGroupHandleSize,
                .max_ray_recursion_depth = vk.maxRayRecursionDepth,
                .max_shader_group_stride = vk.maxShaderGroupStride,
                .shader_group_base_alignment = vk.shaderGroupBaseAlignment,
                .shader_group_handle_capture_replay_size = vk.shaderGroupHandleCaptureReplaySize,
                .max_ray_dispatch_invocation_count = vk.maxRayDispatchInvocationCount,
                .shader_group_handle_alignment = vk.shaderGroupHandleAlignment,
                .max_ray_hit_attribute_size = vk.maxRayHitAttributeSize,
            };
        }
        if (out.implicit_features & ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE)
        {
            auto const & vk = properties_struct.physical_device_acceleration_structure_properties_khr;
            out.acceleration_structure_properties = AccelerationStructureProperties{
                .max_geometry_count = vk.maxGeometryCount,
                .max_instance_count = vk.maxInstanceCount,
                .max_primitive_count = vk.maxPrimitiveCount,
                .max_per_stage_descriptor_acceleration_structures = vk.maxPerStageDescriptorAccelerationStructures,
                .max_per_stage_descriptor_update_after_bind_acceleration_structures = vk.maxPerStageDescriptorUpdateAfterBindAccelerationStructures,
                .max_descriptor_set_acceleration_structures = vk.maxDescriptorSetAccelerationStructures,
                .max_descriptor_set_update_after_bind_acceleration_structures = vk.maxDescriptorSetUpdateAfterBindAccelerationStructures,
                .min_acceleration_structure_scratch_offset_alignment = vk.minAccelerationStructureScratchOffsetAlignment,
            };
        }
        if (out.implicit_features & ImplicitFeatureFlagBits::RAY_TRACING_INVOCATION_REORDER)
        {
            auto const & vk = properties_struct.physical_device_ray_tracing_invocation_reorder_properties_nv;
            out.invocation_reorder_properties = InvocationReorderProperties{
                .invocation_reorder_mode = static_cast<u32>(vk.rayTracingInvocationReorderReorderingHint),
            };
        }
        if (out.implicit_features & ImplicitFeatureFlagBits::MESH_SHADER)
        {
            auto const & vk = properties_struct.physical_device_mesh_shader_properties_ext;
            out.mesh_shading_properties = MeshShaderDeviceProperties{
                .max_task_work_group_total_count = vk.maxTaskWorkGroupTotalCount,
                .max_task_work_group_count = {vk.maxTaskWorkGroupCount[0], vk.maxTaskWorkGroupCount[1], vk.maxTaskWorkGroupCount[2]},
                .max_task_work_group_invocations = vk.maxTaskWorkGroupInvocations,
                .max_task_work_group_size = {vk.maxTaskWorkGroupSize[0], vk.maxTaskWorkGroupSize[1], vk.maxTaskWorkGroupSize[2]},
                .max_task_payload_size = vk.maxTaskPayloadSize,
                .max_task_shared_memory_size = vk.maxTaskSharedMemorySize,
                .max_task_payload_and_shared_memory_size = vk.maxTaskPayloadAndSharedMemorySize,
                .max_mesh_work_group_total_count = vk.maxMeshWorkGroupTotalCount,
                .max_mesh_work_group_count = {vk.maxMeshWorkGroupCount[0], vk.maxMeshWorkGroupCount[1], vk.maxMeshWorkGroupCount[2]},
                .max_mesh_work_group_invocations = vk.maxMeshWorkGroupInvocations,
                .max_mesh_work_group_size = {vk.maxMeshWorkGroupSize[0], vk.maxMeshWorkGroupSize[1], vk.maxMeshWorkGroupSize[2]},
                .max_mesh_shared_memory_size = vk.maxMeshSharedMemorySize,
                .max_mesh_payload_and_shared_memory_size = vk.maxMeshPayloadAndSharedMemorySize,
                .max_mesh_output_memory_size = vk.maxMeshOutputMemorySize,
                .max_mesh_payload_and_output_memory_size = vk.maxMeshPayloadAndOutputMemorySize,
                .max_mesh_output_components = vk.maxMeshOutputComponents,
                .max_mesh_output_vertices = vk.maxMeshOutputVertices,
                .max_mesh_output_primitives = vk.maxMeshOutputPrimitives,
                .max_mesh_output_layers = vk.maxMeshOutputLayers,
                .max_mesh_multiview_view_count = vk.maxMeshMultiviewViewCount,
                .mesh_output_per_vertex_granularity = vk.meshOutputPerVertexGranularity,
                .mesh_output_per_primitive_granularity = vk.meshOutputPerPrimitiveGranularity,
                .max_preferred_task_work_group_invocations = vk.maxPreferredTaskWorkGroupInvocations,
                .max_preferred_mesh_work_group_invocations = vk.maxPreferredMeshWorkGroupInvocations,
                .prefers_local_invocation_vertex_output = vk.prefersLocalInvocationVertexOutput != VK_FALSE,
                .prefers_local_invocation_primitive_output = vk.prefersLocalInvocationPrimitiveOutput != VK_FALSE,
                .prefers_compact_vertex_output = vk.prefersCompactVertexOutput != VK_FALSE,
                .prefers_compact_primitive_output = vk.prefersCompactPrimitiveOutput != VK_FALSE,
            };
        }
        if (out.implicit_features & ImplicitFeatureFlagBits::HOST_IMAGE_COPY)
        {
            auto const & vk = properties_struct.physical_device_host_image_copy_properties_ext;
            HostImageCopyProperties copy{};
            std::ranges::copy(vk.optimalTilingLayoutUUID, copy.optimal_tiling_layout_uuid);
            copy.identical_memory_type_requirements = vk.identicalMemoryTypeRequirements != VK_FALSE;
            out.host_image_copy_properties = copy;
        }

        out.required_subgroup_size_stages = properties_struct.physical_device_subgroup_size_control_properties.requiredSubgroupSizeStages;

        u32 queue_type_props_count = 0;
        std::vector<VkQueueFamilyProperties> queue_props;
        vkGetPhysicalDeviceQueueFamilyProperties(physical_device, &queue_type_props_count, nullptr);
        queue_props.resize(queue_type_props_count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical_device, &queue_type_props_count, queue_props.data());

        out.compute_queue_count = ~0u;
        out.transfer_queue_count = ~0u;
        for (u32 i = 0; i < queue_type_props_count; i++)
        {
            bool const supports_graphics = queue_props[i].queueFlags & VK_QUEUE_GRAPHICS_BIT;
            bool const supports_compute = queue_props[i].queueFlags & VK_QUEUE_COMPUTE_BIT;
            bool const supports_transfer = queue_props[i].queueFlags & VK_QUEUE_TRANSFER_BIT;
            if (out.compute_queue_count == ~0u && !supports_graphics && supports_compute && supports_transfer)
            {
                out.compute_queue_count = std::min(queue_props[i].queueCount, MAX_COMPUTE_QUEUE_COUNT);
            }
            if (out.transfer_queue_count == ~0u && !supports_graphics && !supports_compute && supports_transfer)
            {
                out.transfer_queue_count = std::min(queue_props[i].queueCount, MAX_TRANSFER_QUEUE_COUNT);
            }
        }
        if (out.compute_queue_count == ~0u)
        {
            out.compute_queue_count = 0u;
        }
        if (out.transfer_queue_count == ~0u)
        {
            out.transfer_queue_count = 0u;
        }
        return out;
    }
} // namespace hatsune
