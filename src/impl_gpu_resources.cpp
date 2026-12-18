#include "impl_core.hpp"

#include "impl_gpu_resources.hpp"
#include "impl_device.hpp"

#include "impl_instance.hpp"
#include <hatsune/detail/bindings.inc>
#include <format>
#include <hatsune/profiling.hpp>

namespace hatsune
{
    auto to_string(GPUResourceId id) -> std::string
    {
        return std::format("index: {}, version: {}", static_cast<u32>(id.index), static_cast<u32>(id.version));
    }

    auto to_string(ImageId id) -> std::string
    {
        return to_string(std::bit_cast<GPUResourceId>(id));
    }

    auto to_string(ImageViewId id) -> std::string
    {
        return to_string(std::bit_cast<GPUResourceId>(id));
    }

    auto to_string(SamplerId id) -> std::string
    {
        return to_string(std::bit_cast<GPUResourceId>(id));
    }

    auto to_string(BlasId id) -> std::string
    {
        return to_string(std::bit_cast<GPUResourceId>(id));
    }

    auto to_string(TlasId id) -> std::string
    {
        return to_string(std::bit_cast<GPUResourceId>(id));
    }

    auto to_string(ImageViewType const & type) -> std::string_view
    {
        switch (type)
        {
        case ImageViewType::REGULAR_1D: return "REGULAR_1D";
        case ImageViewType::REGULAR_2D: return "REGULAR_2D";
        case ImageViewType::REGULAR_3D: return "REGULAR_3D";
        case ImageViewType::CUBE: return "CUBE";
        case ImageViewType::REGULAR_1D_ARRAY: return "REGULAR_1D_ARRAY";
        case ImageViewType::REGULAR_2D_ARRAY: return "REGULAR_2D_ARRAY";
        case ImageViewType::CUBE_ARRAY: return "CUBE_ARRAY";
        default: return "UNKNOWN";
        }
    }

    auto DescriptorHeapLayout::plan(ImplInstance * instance, DeviceInfo const & info) -> BackendResult
    {
        auto const index = info.physical_device_index;
        auto const physical_device = instance->device_internals[index].vk_handle;
        has_as = (instance->device_properties[index].implicit_features & ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE) != ImplicitFeatureFlagBits::NONE;
        auto const valid_count = [](u32 count) { return count > 0 && count <= GpuResourcePool<>::MAX_RESOURCE_COUNT; };
        if (!valid_count(info.max_allowed_buffers))
            return BackendResult::DEVICE_DOES_NOT_SUPPORT_BUFFER_COUNT;
        if (!valid_count(info.max_allowed_images))
            return BackendResult::DEVICE_DOES_NOT_SUPPORT_IMAGE_COUNT;
        if (!valid_count(info.max_allowed_samplers))
            return BackendResult::DEVICE_DOES_NOT_SUPPORT_SAMPLER_COUNT;
        if (has_as && !valid_count(info.max_allowed_acceleration_structures))
            return BackendResult::DEVICE_DOES_NOT_SUPPORT_ACCELERATION_STRUCTURE_COUNT;

        VkPhysicalDeviceProperties2 properties{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &props};
        vkGetPhysicalDeviceProperties2(physical_device, &properties);
        if (props.maxPushDataSize < hatsune::MAX_PUSH_DATA_SIZE)
            return BackendResult::ERROR_FEATURE_NOT_PRESENT;

        // Keep the Slang set/binding decorations as a portable SPIR-V ABI. They are
        // mapped at shader creation, never backed by a VkDescriptorSet or a layout.
        auto map = [&](u32 binding, u64 & end, u32 count, u64 size, u64 alignment, VkSpirvResourceTypeFlagsEXT mask)
        {
            auto const offset = align_up(end, alignment);
            auto const stride = align_up(size, alignment);
            end = offset + count * stride;
            mappings[binding] = {
                .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_AND_BINDING_MAPPING_EXT,
                .descriptorSet = 0,
                .firstBinding = binding,
                .bindingCount = 1,
                .resourceMask = mask,
                .source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT,
                .sourceData = {.constantOffset = {.heapOffset = static_cast<u32>(offset), .heapArrayStride = static_cast<u32>(stride)}},
            };
        };
        resource_end = sampler_end = 0;
        auto const buffer_mask = VK_SPIRV_RESOURCE_TYPE_READ_ONLY_STORAGE_BUFFER_BIT_EXT | VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT;
        map(HATSUNE_STORAGE_BUFFER_BINDING, resource_end, info.max_allowed_buffers, props.bufferDescriptorSize, props.bufferDescriptorAlignment, buffer_mask);
        map(HATSUNE_STORAGE_IMAGE_BINDING, resource_end, info.max_allowed_images, props.imageDescriptorSize, props.imageDescriptorAlignment, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_IMAGE_BIT_EXT | VK_SPIRV_RESOURCE_TYPE_READ_ONLY_IMAGE_BIT_EXT);
        map(HATSUNE_SAMPLED_IMAGE_BINDING, resource_end, info.max_allowed_images, props.imageDescriptorSize, props.imageDescriptorAlignment, VK_SPIRV_RESOURCE_TYPE_SAMPLED_IMAGE_BIT_EXT);
        map(HATSUNE_SAMPLER_BINDING, sampler_end, info.max_allowed_samplers, props.samplerDescriptorSize, props.samplerDescriptorAlignment, VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT);
        map(HATSUNE_BUFFER_DEVICE_ADDRESS_BUFFER_BINDING, resource_end, 1, props.bufferDescriptorSize, props.bufferDescriptorAlignment, buffer_mask);
        if (has_as)
        {
            auto const descriptor_size = r_cast<PFN_vkGetPhysicalDeviceDescriptorSizeEXT>(
                vkGetInstanceProcAddr(instance->vk_instance, "vkGetPhysicalDeviceDescriptorSizeEXT"));
            if (!descriptor_size)
                return BackendResult::ERROR_EXTENSION_NOT_PRESENT;
            auto const size = descriptor_size(physical_device, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR);
            map(HATSUNE_ACCELERATION_STRUCTURE_BINDING, resource_end, info.max_allowed_acceleration_structures, size,
                props.bufferDescriptorAlignment, VK_SPIRV_RESOURCE_TYPE_ACCELERATION_STRUCTURE_BIT_EXT);
        }
        resource_end = align_up(resource_end, std::max(props.bufferDescriptorAlignment, props.imageDescriptorAlignment));
        if (resource_end > UINT32_MAX || resource_end + props.minResourceHeapReservedRange > props.maxResourceHeapSize)
            return BackendResult::ERROR_OUT_OF_DEVICE_MEMORY;
        if (sampler_end > UINT32_MAX || sampler_end + props.minSamplerHeapReservedRange > props.maxSamplerHeapSize)
            return BackendResult::DEVICE_DOES_NOT_SUPPORT_SAMPLER_COUNT;

        return BackendResult::SUCCESS;
    }

    auto GPUShaderResourceTable::initialize(ImplDevice * owner, DescriptorHeapLayout const & layout) -> BackendResult
    {
        device = owner->vk_device;
        allocator = owner->vma_allocator;
        write_resources = r_cast<PFN_vkWriteResourceDescriptorsEXT>(vkGetDeviceProcAddr(device, "vkWriteResourceDescriptorsEXT"));
        write_samplers = r_cast<PFN_vkWriteSamplerDescriptorsEXT>(vkGetDeviceProcAddr(device, "vkWriteSamplerDescriptorsEXT"));
        bind_resources = r_cast<PFN_vkCmdBindResourceHeapEXT>(vkGetDeviceProcAddr(device, "vkCmdBindResourceHeapEXT"));
        bind_samplers = r_cast<PFN_vkCmdBindSamplerHeapEXT>(vkGetDeviceProcAddr(device, "vkCmdBindSamplerHeapEXT"));
        push_data = r_cast<PFN_vkCmdPushDataEXT>(vkGetDeviceProcAddr(device, "vkCmdPushDataEXT"));
        if (!write_resources || !write_samplers || !bind_resources || !bind_samplers || !push_data)
            return BackendResult::ERROR_EXTENSION_NOT_PRESENT;

        auto const & info = owner->info;
        auto const & props = layout.props;
        mappings = layout.mappings;
        shader_mapping = {
            .sType = VK_STRUCTURE_TYPE_SHADER_DESCRIPTOR_SET_AND_BINDING_MAPPING_INFO_EXT,
            .mappingCount = layout.has_as ? 6u : 5u,
            .pMappings = mappings.data(),
        };

        // The driver owns the tail of each heap; no resource ID can address it.
        auto allocate = [&](Heap & heap, u64 end, u64 reserved, u64 alignment) -> BackendResult
        {
            VkBufferCreateInfo const buffer{
                .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                .size = end + reserved + alignment - 1,
                .usage = VK_BUFFER_USAGE_DESCRIPTOR_HEAP_BIT_EXT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                .sharingMode = owner->valid_vk_queue_type_count > 1 ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE,
                .queueFamilyIndexCount = owner->valid_vk_queue_type_count,
                .pQueueFamilyIndices = owner->valid_vk_queue_families.data(),
            };
            VmaAllocationCreateInfo const memory{
                .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
                .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
                .requiredFlags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            };
            VmaAllocationInfo allocation = {};
            auto result = vmaCreateBuffer(allocator, &buffer, &memory, &heap.buffer, &heap.allocation, &allocation);
            if (result != VK_SUCCESS)
                return static_cast<BackendResult>(result);
            VkBufferDeviceAddressInfo const address_info{.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = heap.buffer};
            auto const address = vkGetBufferDeviceAddress(device, &address_info);
            auto const base = align_up(address, alignment);
            heap.mapped = static_cast<std::byte *>(allocation.pMappedData) + (base - address);
            heap.binding.heapRange = {base, end + reserved};
            heap.binding.reservedRangeOffset = end;
            heap.binding.reservedRangeSize = reserved;
            return BackendResult::SUCCESS;
        };
        auto result = allocate(resources, layout.resource_end, props.minResourceHeapReservedRange, props.resourceHeapAlignment);
        if (result != BackendResult::SUCCESS)
            return result;
        result = allocate(samplers, layout.sampler_end, props.minSamplerHeapReservedRange, props.samplerHeapAlignment);
        if (result != BackendResult::SUCCESS)
            return result;

        auto init_slots = [](auto & pool, u32 count)
        {
            pool.max_resources = count;
            pool.hot_data = decltype(pool.hot_data)(count);
        };
        init_slots(buffer_slots, info.max_allowed_buffers);
        init_slots(image_slots, info.max_allowed_images);
        init_slots(sampler_slots, info.max_allowed_samplers);
        if (layout.has_as)
        {
            init_slots(tlas_slots, info.max_allowed_acceleration_structures);
            init_slots(blas_slots, info.max_allowed_acceleration_structures);
        }
        VkBufferDeviceAddressInfo const address_info{.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = owner->buffer_device_address_buffer};
        VkDeviceAddressRangeEXT const range{vkGetBufferDeviceAddress(device, &address_info), info.max_allowed_buffers * sizeof(u64)};
        return write(HATSUNE_BUFFER_DEVICE_ADDRESS_BUFFER_BINDING, 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, {.pAddressRange = &range});
    }

    void GPUShaderResourceTable::bind(VkCommandBuffer commands) const
    {
        bind_resources(commands, &resources.binding);
        bind_samplers(commands, &samplers.binding);
    }

    auto GPUShaderResourceTable::write(u32 binding, u32 index, VkDescriptorType type, VkResourceDescriptorDataEXT data) const -> BackendResult
    {
        auto const & region = mappings[binding].sourceData.constantOffset;
        auto const offset = region.heapOffset + static_cast<u64>(index) * region.heapArrayStride;
        VkHostAddressRangeEXT const dst{resources.mapped + offset, region.heapArrayStride};
        VkResourceDescriptorInfoEXT const descriptor{.sType = VK_STRUCTURE_TYPE_RESOURCE_DESCRIPTOR_INFO_EXT, .type = type, .data = data};
        return static_cast<BackendResult>(write_resources(device, 1, &descriptor, &dst));
    }

    auto GPUShaderResourceTable::write_buffer(u32 index, VkDeviceAddress address, VkDeviceSize size) const -> BackendResult
    {
        VkDeviceAddressRangeEXT const range{address, size};
        return write(HATSUNE_STORAGE_BUFFER_BINDING, index, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, {.pAddressRange = &range});
    }

    auto GPUShaderResourceTable::write_tlas(u32 index, VkDeviceAddress address, VkDeviceSize size) const -> BackendResult
    {
        VkDeviceAddressRangeEXT const range{address, size};
        return write(HATSUNE_ACCELERATION_STRUCTURE_BINDING, index, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, {.pAddressRange = &range});
    }

    auto GPUShaderResourceTable::write_image(u32 index, VkImageViewCreateInfo const & view, ImageUsageFlags usage) const -> BackendResult
    {
        VkImageDescriptorInfoEXT const image{.sType = VK_STRUCTURE_TYPE_IMAGE_DESCRIPTOR_INFO_EXT, .pView = &view, .layout = VK_IMAGE_LAYOUT_GENERAL};
        if ((usage & ImageUsageFlagBits::SHADER_STORAGE) != ImageUsageFlagBits::NONE)
        {
            auto result = write(HATSUNE_STORAGE_IMAGE_BINDING, index, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, {.pImage = &image});
            if (result != BackendResult::SUCCESS)
                return result;
        }
        if ((usage & ImageUsageFlagBits::SHADER_SAMPLED) != ImageUsageFlagBits::NONE)
            return write(HATSUNE_SAMPLED_IMAGE_BINDING, index, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, {.pImage = &image});
        return BackendResult::SUCCESS;
    }

    auto GPUShaderResourceTable::write_sampler(u32 index, VkSamplerCreateInfo const & sampler) const -> BackendResult
    {
        auto const stride = mappings[HATSUNE_SAMPLER_BINDING].sourceData.constantOffset.heapArrayStride;
        VkHostAddressRangeEXT const dst{samplers.mapped + static_cast<u64>(index) * stride, stride};
        return static_cast<BackendResult>(write_samplers(device, 1, &sampler, &dst));
    }

    void GPUShaderResourceTable::cleanup()
    {
        [[maybe_unused]] auto print_remaining = [&](std::string prefix, auto & sro)
        {
            std::string ret{prefix + "\nthis can happen due to not waiting for the gpu to finish executing, as hatsune defers destruction. List of survivors:\n"};
            for (u32 page_i = 0; page_i < sro.valid_page_count.load(); ++page_i)
            {
                auto & page = sro.paged_data[page_i];
                if (page)
                {
                    for (u32 i = 0; i < GpuResourcePool<>::PAGE_SIZE; ++i)
                    {
                        auto & slot = (*page.get())[i];
                        u32 const resource_i = page_i * GpuResourcePool<>::PAGE_SIZE + i;
                        if (resource_i >= sro.max_resources)
                            break;
                        bool const non_zero_refcount = GpuResourcePool<>::get_refcnt(sro.version_refcnt_of_slot(resource_i)) != 0;
                        if (non_zero_refcount)
                        {
                            ret += std::format("debug name : \"{}\"", slot.info.name.view());
                            ret += "\n";
                        }
                    }
                }
            }
            return ret;
        };
        HATSUNE_ASSERT(buffer_slots.free_index_stack.size() == buffer_slots.next_index, print_remaining("Detected leaked buffers; not all buffers have been destroyed before destroying the device;", buffer_slots));
        HATSUNE_ASSERT(image_slots.free_index_stack.size() == image_slots.next_index, print_remaining("Detected leaked images; not all images have been destroyed before destroying the device;", image_slots));
        HATSUNE_ASSERT(sampler_slots.free_index_stack.size() == sampler_slots.next_index, print_remaining("Detected leaked samplers; not all samplers have been destroyed before destroying the device;", sampler_slots));
        HATSUNE_ASSERT(tlas_slots.free_index_stack.size() == tlas_slots.next_index, print_remaining("Leaked TLAS", tlas_slots));
        HATSUNE_ASSERT(blas_slots.free_index_stack.size() == blas_slots.next_index, print_remaining("Leaked BLAS", blas_slots));
        vmaDestroyBuffer(allocator, samplers.buffer, samplers.allocation);
        vmaDestroyBuffer(allocator, resources.buffer, resources.allocation);
    }
} // namespace hatsune
