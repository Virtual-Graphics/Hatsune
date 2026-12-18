#include "impl_core.hpp"

#include "impl_device.hpp"

#include <unordered_set>
#include <utility>
#include "hatsune/core.hpp"
#include "impl_features.hpp"
#include "impl_swapchain.hpp"
#include "impl_instance.hpp"
#include <hatsune/profiling.hpp>

/// --- Begin Helpers ---

namespace
{
    // Resources are shared across all queue families.
    // Concurrent sharing requires at least two distinct families, with a single family it must be exclusive.
    auto resource_sharing_mode(ImplDevice * self) -> VkSharingMode
    {
        return self->valid_vk_queue_type_count > 1 ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
    }

    auto initialize_image_create_info_from_image_info(ImplDevice * self, ImageInfo const & image_info) -> VkImageCreateInfo
    {
        HATSUNE_ASSERT(std::popcount(image_info.sample_count) == 1 && image_info.sample_count <= 8, "image samples must be power of two and between 1 and 64(inclusive)");
        HATSUNE_ASSERT(
            image_info.size.x > 0 &&
                image_info.size.y > 0 &&
                image_info.size.z > 0,
            "image (x,y,z) dimensions must be greater then 0");
        HATSUNE_ASSERT(image_info.array_layer_count > 0, "image array layer count must be greater then 0");
        HATSUNE_ASSERT(image_info.mip_level_count > 0, "image mip level count must be greater then 0");

        auto const vk_image_type = static_cast<VkImageType>(image_info.dimensions - 1);

        VkImageCreateFlags vk_image_create_flags = image_info.flags.data;

        VkImageCreateInfo vk_image_create_info{
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .pNext = nullptr,
            .flags = vk_image_create_flags,
            .imageType = vk_image_type,
            .format = static_cast<VkFormat>(image_info.format),
            .extent = {image_info.size.x, image_info.size.y, image_info.size.z},
            .mipLevels = image_info.mip_level_count,
            .arrayLayers = image_info.array_layer_count,
            .samples = static_cast<VkSampleCountFlagBits>(image_info.sample_count),
            .tiling = VK_IMAGE_TILING_OPTIMAL,
            .usage = image_info.usage.data,
            .sharingMode = resource_sharing_mode(self),
            .queueFamilyIndexCount = self->valid_vk_queue_type_count,
            .pQueueFamilyIndices = self->valid_vk_queue_families.data(),
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
        return vk_image_create_info;
    }
    using namespace hatsune::types;

    inline auto create_buffer_use_flags(ImplDevice * self) -> VkBufferUsageFlags
    {
        VkBufferUsageFlags result = VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                    VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                                    VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                    VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                    VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
        if (self->properties.implicit_features & ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE)
        {
            result |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                      VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR;
        }
        if (self->properties.implicit_features & ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE)
        {
            result |= VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR;
        }
        return result;
    }
} // namespace

auto ImplDevice::ImplQueue::initialize(VkDevice a_vk_device) -> BackendResult
{
    VkSemaphoreTypeCreateInfo timeline_ci{
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
        .pNext = nullptr,
        .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
        .initialValue = 0,
    };

    VkSemaphoreCreateInfo const vk_semaphore_create_info{
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
        .pNext = &timeline_ci,
        .flags = {},
    };

    vkGetDeviceQueue(a_vk_device, vk_queue_type_index, queue_index, &this->vk_queue);
    BackendResult result = BackendResult::SUCCESS;
    if (this->vk_queue == VK_NULL_HANDLE)
    {
        result = BackendResult::ERROR_COULD_NOT_QUERY_QUEUE;
    }
    if (result != BackendResult::SUCCESS)
        return result;

    result = static_cast<BackendResult>(vkCreateSemaphore(a_vk_device, &vk_semaphore_create_info, nullptr, &this->gpu_queue_local_timeline));
    if (result != BackendResult::SUCCESS)
        return result;

    return result;
}

void ImplDevice::ImplQueue::cleanup(VkDevice device)
{
    if (this->gpu_queue_local_timeline)
    {
        vkDestroySemaphore(device, this->gpu_queue_local_timeline, nullptr);
    }
}

auto ImplDevice::ImplQueue::get_oldest_pending_submit(VkDevice a_vk_device, std::optional<u64> & out) -> BackendResult
{
    if (this->gpu_queue_local_timeline)
    {
        u64 latest_gpu = {};
        auto result = static_cast<BackendResult>(vkGetSemaphoreCounterValue(a_vk_device, this->gpu_queue_local_timeline, &latest_gpu));
        if (result != BackendResult::SUCCESS)
            return result;

        // WORKAROUND
        // AMD RDNA4 drivers sometimes return 0xFF.. instead of returning device lost.
        if (latest_gpu == 0xFFFFFFFFFFFFFFFF)
        {
            return BackendResult::ERROR_DEVICE_LOST;
        }

        u64 latest_cpu = this->latest_pending_submit_timeline_value.load(std::memory_order::acquire);

        bool const cpu_ahead_of_gpu = latest_cpu > latest_gpu;
        if (cpu_ahead_of_gpu)
        {
            out = latest_gpu;
        }
    }
    return BackendResult::SUCCESS;
}

auto ImplDevice::create_buffer(BufferInfo const & info, BufferId & out_id, ImplMemoryBlock * opt_memory_block, usize opt_offset) -> BackendResult
{
    auto * self = this;
    BackendResult result = BackendResult::SUCCESS;
    if (!info.size)
        return BackendResult::INVALID_BUFFER_INFO;
    auto slot_opt = self->gpu_sro_table.buffer_slots.try_create_slot();
    if (!slot_opt)
        return BackendResult::EXCEEDED_MAX_BUFFERS;
    auto [id, ret, hot_data] = slot_opt.value();

    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            if (hot_data.vk_buffer)
                vmaDestroyBuffer(self->vma_allocator, hot_data.vk_buffer, ret.vma_allocation);
            self->gpu_sro_table.buffer_slots.unsafe_destroy_zombie_slot(id);
        }
    };

    ret.info = info;

    VkBufferCreateInfo const vk_buffer_create_info{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .pNext = nullptr,
        .flags = {},
        .size = static_cast<VkDeviceSize>(ret.info.size),
        .usage = create_buffer_use_flags(self),
        .sharingMode = resource_sharing_mode(self),
        .queueFamilyIndexCount = self->valid_vk_queue_type_count, // Buffers are always shared across all queues.
        .pQueueFamilyIndices = self->valid_vk_queue_families.data(),
    };

    bool host_accessible = false;
    VmaAllocationCreateFlags vma_allocation_flags = opt_memory_block != nullptr ? opt_memory_block->info.flags.data : info.memory_flags.data;
    if (((vma_allocation_flags & MemoryFlagBits::HOST_ACCESS_RANDOM.data) != 0u) ||
        ((vma_allocation_flags & MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE.data) != 0u))
    {
        vma_allocation_flags |= VMA_ALLOCATION_CREATE_MAPPED_BIT;
        host_accessible = true;
    }

    VmaAllocationInfo vma_allocation_info = {};
    if (opt_memory_block == nullptr)
    {

        VmaAllocationCreateInfo const vma_allocation_create_info{
            .flags = vma_allocation_flags,
            .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
            // buffer_host_address exposes persistent pointers without a manual flush/invalidate API.
            .requiredFlags = host_accessible ? VkMemoryPropertyFlags{VK_MEMORY_PROPERTY_HOST_COHERENT_BIT} : 0u,
            .preferredFlags = {},
            .memoryTypeBits = std::numeric_limits<u32>::max(),
            .pool = nullptr,
            .pUserData = nullptr,
            .priority = 0.5f,
        };

        result = static_cast<BackendResult>(vmaCreateBuffer(
            self->vma_allocator,
            &vk_buffer_create_info,
            &vma_allocation_create_info,
            &hot_data.vk_buffer,
            &ret.vma_allocation,
            &vma_allocation_info));
        if (result != BackendResult::SUCCESS)
            return result;

        if (host_accessible)
        {
            hot_data.host_address = vma_allocation_info.pMappedData;
        }
    }
    else
    {
        auto const & mem_block = *opt_memory_block;

        bool const invalidMemoryFlags = info.memory_flags != MemoryFlagBits::NONE;
        if (invalidMemoryFlags)
        {
            // Must be stored in result, the on-error defer keys off it.
            result = BackendResult::ERROR_ALLOC_FLAGS_MUST_BE_ZERO_ON_BLOCK_ALLOCATION;
        }
        if (result != BackendResult::SUCCESS)
            return result;

        // copy flags from memory block to buffer info.
        ret.info.memory_flags = opt_memory_block->info.flags;

        ret.opt_memory_block = opt_memory_block;
        result = static_cast<BackendResult>(vkCreateBuffer(self->vk_device, &vk_buffer_create_info, nullptr, &hot_data.vk_buffer));
        if (result != BackendResult::SUCCESS)
            return result;

        result = static_cast<BackendResult>(vmaBindBufferMemory2(
            self->vma_allocator,
            mem_block.allocation,
            opt_offset,
            hot_data.vk_buffer,
            {}));
        // On failure the defer destroys the buffer.
        if (result != BackendResult::SUCCESS)
            return result;

        if (host_accessible)
        {
            hot_data.host_address = static_cast<void *>(static_cast<u8 *>(opt_memory_block->alloc_info.pMappedData) + opt_offset);
        }
    }

    VkBufferDeviceAddressInfo const vk_buffer_device_address_info{
        .sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
        .pNext = nullptr,
        .buffer = hot_data.vk_buffer,
    };

    hot_data.device_address = vkGetBufferDeviceAddress(self->vk_device, &vk_buffer_device_address_info);

    self->buffer_device_address_buffer_host_ptr[id.index] = hot_data.device_address;

    self->name_object(VK_OBJECT_TYPE_BUFFER, std::bit_cast<u64>(hot_data.vk_buffer), ret.info.name);

    {
        result = self->gpu_sro_table.write_buffer(id.index, hot_data.device_address, ret.info.size);
        if (result != BackendResult::SUCCESS)
            return result;
    }

    if (opt_memory_block)
        opt_memory_block->inc_child_refcnt();
    out_id = {id.index, id.version};
    return result;
}

static auto create_image_helper(ImplDevice * self, ImageInfo const & info, ImageId & out_id, ImplMemoryBlock * opt_memory_block, usize opt_offset) -> BackendResult
{
    BackendResult result = BackendResult::SUCCESS;
    /// --- Begin Validation ---

    if (!(info.dimensions >= 1 && info.dimensions <= 3))
    {
        return BackendResult::INVALID_IMAGE_INFO;
    }

    /// --- End Validation ---

    auto slot_opt = self->gpu_sro_table.image_slots.try_create_slot();
    if (!slot_opt.has_value())
    {
        result = BackendResult::EXCEEDED_MAX_IMAGES;
    }
    if (result != BackendResult::SUCCESS)
        return result;
    auto [id, ret, hot_data] = slot_opt.value();

    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            if (ret.view_slot.vk_image_view)
            {
                vkDestroyImageView(self->vk_device, ret.view_slot.vk_image_view, nullptr);
            }
            if (ret.vk_image)
            {
                // A null allocation (memory block images) only destroys the image.
                vmaDestroyImage(self->vma_allocator, ret.vk_image, ret.vma_allocation);
            }
            // Must come last, it clears the slot.
            self->gpu_sro_table.image_slots.unsafe_destroy_zombie_slot(id);
        }
    };

    VkImageViewType vk_image_view_type = {};
    if (info.array_layer_count > 1)
    {
        vk_image_view_type = static_cast<VkImageViewType>(info.dimensions + 3);
    }
    else
    {
        vk_image_view_type = static_cast<VkImageViewType>(info.dimensions - 1);
    }

    ret.info = info;
    ret.view_slot.info = ImageViewInfo{
        .type = static_cast<ImageViewType>(vk_image_view_type),
        .format = ret.info.format,
        .image = std::bit_cast<ImageId>(id),
        .slice = ImageMipArraySlice{
            .base_mip_level = 0,
            .level_count = info.mip_level_count,
            .base_array_layer = 0,
            .layer_count = info.array_layer_count,
        },
        .name = info.name,
    };

    ret.aspect_flags = infer_aspect_from_format(info.format);
    VkImageViewCreateInfo vk_image_view_create_info{
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .pNext = nullptr,
        .flags = {},
        .image = {}, // FILL THIS LATER!
        .viewType = vk_image_view_type,
        .format = static_cast<VkFormat>(info.format),
        .components = VkComponentMapping{
            .r = VK_COMPONENT_SWIZZLE_IDENTITY,
            .g = VK_COMPONENT_SWIZZLE_IDENTITY,
            .b = VK_COMPONENT_SWIZZLE_IDENTITY,
            .a = VK_COMPONENT_SWIZZLE_IDENTITY,
        },
        .subresourceRange = {
            .aspectMask = ret.aspect_flags,
            .baseMipLevel = 0,
            .levelCount = info.mip_level_count,
            .baseArrayLayer = 0,
            .layerCount = info.array_layer_count,
        },
    };
    VkImageCreateInfo const vk_image_create_info = initialize_image_create_info_from_image_info(self, info);
    if (opt_memory_block == nullptr)
    {
        VmaAllocationCreateInfo const vma_allocation_create_info{
            .flags = info.memory_flags.data,
            .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
            .requiredFlags = {},
            .preferredFlags = {},
            .memoryTypeBits = std::numeric_limits<u32>::max(),
            .pool = nullptr,
            .pUserData = nullptr,
            .priority = 0.5f,
        };

        result = static_cast<BackendResult>(vmaCreateImage(self->vma_allocator, &vk_image_create_info, &vma_allocation_create_info, &ret.vk_image, &ret.vma_allocation, nullptr));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_IMAGE;

        vk_image_view_create_info.image = ret.vk_image;
        result = static_cast<BackendResult>(vkCreateImageView(self->vk_device, &vk_image_view_create_info, nullptr, &ret.view_slot.vk_image_view));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_DEFAULT_IMAGE_VIEW;
    }
    else
    {
        ImplMemoryBlock const & mem_block = *opt_memory_block;

        bool const invalidMemoryFlags = info.memory_flags != MemoryFlagBits::NONE;
        if (invalidMemoryFlags)
        {
            // Must be stored in result, the on-error defer keys off it.
            result = BackendResult::ERROR_ALLOC_FLAGS_MUST_BE_ZERO_ON_BLOCK_ALLOCATION;
        }
        if (result != BackendResult::SUCCESS)
            return result;

        // copy flags from memory block to image info.
        ret.info.memory_flags = opt_memory_block->info.flags;

        ret.opt_memory_block = opt_memory_block;
        result = static_cast<BackendResult>(vkCreateImage(self->vk_device, &vk_image_create_info, nullptr, &ret.vk_image));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_IMAGE;

        result = static_cast<BackendResult>(vmaBindImageMemory2(
            self->vma_allocator,
            mem_block.allocation,
            opt_offset,
            ret.vk_image,
            {}));
        // On failure the defer destroys the image.
        if (result != BackendResult::SUCCESS)
            return result;

        vk_image_view_create_info.image = ret.vk_image;
        result = static_cast<BackendResult>(vkCreateImageView(self->vk_device, &vk_image_view_create_info, nullptr, &ret.view_slot.vk_image_view));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_DEFAULT_IMAGE_VIEW;

    }

    self->name_object(VK_OBJECT_TYPE_IMAGE, std::bit_cast<u64>(ret.vk_image), ret.info.name);
    self->name_object(VK_OBJECT_TYPE_IMAGE_VIEW, std::bit_cast<u64>(ret.view_slot.vk_image_view), ret.info.name);

    {
        result = self->gpu_sro_table.write_image(id.index, vk_image_view_create_info, ret.info.usage);
        if (result != BackendResult::SUCCESS)
            return result;
    }
    if (opt_memory_block)
        opt_memory_block->inc_child_refcnt();
    out_id = {id.index, id.version};
    return result;
}

static auto create_acceleration_structure(
    ImplDevice * self,
    auto & table,
    VkAccelerationStructureTypeKHR vk_as_type,
    auto const & info,
    auto & out_id,
    std::optional<BufferOffsetPair> storage = {},
    ImplMemoryBlock * block = nullptr,
    usize block_offset = 0) -> BackendResult
{
    if (!(self->properties.implicit_features & ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE))
        return BackendResult::INVALID_WITHOUT_ENABLING_RAY_TRACING;
    if (storage)
    {
        if (!self->gpu_sro_table.buffer_slots.is_id_valid(storage->buffer))
            return BackendResult::INVALID_BUFFER_ID;
        auto const size = self->slot(storage->buffer).info.size;
        if (storage->offset > size || info.size > size - storage->offset)
            return BackendResult::RANGE_OUT_OF_BOUNDS;
    }
    auto slot_opt = table.try_create_slot();
    if (!slot_opt)
        return BackendResult::EXCEEDED_MAX_ACCELERATION_STRUCTURES;
    BackendResult result = BackendResult::SUCCESS;
    auto [id, ret, hot_data] = slot_opt.value();
    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            if (hot_data.vk_acceleration_structure)
                self->vkDestroyAccelerationStructureKHR(self->vk_device, hot_data.vk_acceleration_structure, nullptr);
            // Only destroy buffers this acceleration structure owns, never a user provided one.
            // Must happen before the slot is cleared.
            if (ret.owns_buffer && !ret.buffer_id.is_empty())
            {
                [[maybe_unused]] auto const _ignore = self->release(ret.buffer_id);
            }
            table.unsafe_destroy_zombie_slot(id);
        }
    };

    ret.info = info;

    if (storage)
    {
        ret.buffer_id = storage->buffer;
        ret.offset = storage->offset;
        ret.owns_buffer = false;
    }
    else
    {
        BufferInfo const buffer_info{.size = info.size, .name = std::format("{} buf", info.name.view())};
        result = self->create_buffer(buffer_info, ret.buffer_id, block, block_offset);
        if (result != BackendResult::SUCCESS)
            return result;
        ret.offset = 0;
        ret.owns_buffer = true;
    }
    ret.vk_buffer = self->hot_slot(ret.buffer_id).vk_buffer;

    VkAccelerationStructureCreateInfoKHR vk_create_info = {
        .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR,
        .pNext = nullptr,
        .createFlags = {}, // VK_ACCELERATION_STRUCTURE_CREATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT_KHR,
        .buffer = self->hot_slot(ret.buffer_id).vk_buffer,
        .offset = ret.offset,
        .size = ret.info.size,
        .type = vk_as_type,
        .deviceAddress = {},
    };
    result = static_cast<BackendResult>(self->vkCreateAccelerationStructureKHR(self->vk_device, &vk_create_info, nullptr, &hot_data.vk_acceleration_structure));
    if (result != BackendResult::SUCCESS)
        return result;

    auto vk_acceleration_structure_device_address_info_khr = VkAccelerationStructureDeviceAddressInfoKHR{
        .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR,
        .pNext = nullptr,
        .accelerationStructure = hot_data.vk_acceleration_structure,
    };
    hot_data.device_address = self->vkGetAccelerationStructureDeviceAddressKHR(
        self->vk_device,
        &vk_acceleration_structure_device_address_info_khr);

    self->name_object(VK_OBJECT_TYPE_ACCELERATION_STRUCTURE_KHR, std::bit_cast<u64>(hot_data.vk_acceleration_structure), ret.info.name);

    if (vk_as_type == VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR)
    {
        result = self->gpu_sro_table.write_tlas(id.index, hot_data.device_address, ret.info.size);
        if (result != BackendResult::SUCCESS)
            return result;
    }

    out_id = {id.index, id.version};
    return result;
}

/// --- End Helpers ---

// --- Begin API Functions ---

auto Device::device_memory_report() const -> DeviceMemoryReport
{
    auto * self = object;
    std::shared_lock lifetime_lock{self->gpu_sro_table.lifetime_lock};
    DeviceMemoryReport report;
    std::unordered_set<ImplMemoryBlock *> mem_blocks;
    for (u32 bi = 0; bi < self->gpu_sro_table.buffer_slots.next_index; ++bi)
    {
        u64 version_refcnt = self->gpu_sro_table.buffer_slots.version_refcnt_of_slot(bi);
        if (GpuResourcePool<>::get_refcnt(version_refcnt) > 0)
        {
            hatsune::BufferId id = {bi, GpuResourcePool<>::get_version(version_refcnt)};
            auto & slot = self->gpu_sro_table.buffer_slots.unsafe_get(id);
            auto & hot_slot = self->gpu_sro_table.buffer_slots.unsafe_get_hot(id);
            if (hot_slot.vk_buffer == nullptr)
            {
                continue;
            }

            bool const aliased = slot.vma_allocation == nullptr;
            u64 memory_size = {};
            if (!aliased)
            {
                VmaAllocationInfo vma_alloc_info = {};
                vmaGetAllocationInfo(self->vma_allocator, slot.vma_allocation, &vma_alloc_info);
                memory_size = vma_alloc_info.size;
                report.total_buffer_device_memory_use += memory_size;
            }
            else
            {
                auto requirements = buffer_memory_requirements(slot.info);
                memory_size = requirements.size;
            }

            if (slot.opt_memory_block != nullptr)
            {
                mem_blocks.insert(slot.opt_memory_block);
            }

            report.buffer_list.push_back({id, memory_size, aliased});
        }
    }

    for (u32 ii = 0; ii < self->gpu_sro_table.image_slots.next_index; ++ii)
    {
        u64 version_refcnt = self->gpu_sro_table.image_slots.version_refcnt_of_slot(ii);
        if (GpuResourcePool<>::get_refcnt(version_refcnt) > 0)
        {
            hatsune::ImageId id = {ii, GpuResourcePool<>::get_version(version_refcnt)};
            auto & slot = self->gpu_sro_table.image_slots.unsafe_get(id);
            if (slot.vk_image == nullptr)
            {
                continue;
            }

            bool const aliased = slot.vma_allocation == nullptr;
            u64 memory_size = {};
            if (!aliased)
            {
                VmaAllocationInfo vma_alloc_info = {};
                vmaGetAllocationInfo(self->vma_allocator, slot.vma_allocation, &vma_alloc_info);
                memory_size = vma_alloc_info.size;
                report.total_image_device_memory_use += memory_size;
            }
            else
            {
                auto requirements = image_memory_requirements(slot.info);
                memory_size = requirements.size;
            }

            if (slot.opt_memory_block != nullptr)
            {
                mem_blocks.insert(slot.opt_memory_block);
            }

            report.image_list.push_back({id, memory_size, aliased});
        }
    }

    for (u32 ti = 0; ti < self->gpu_sro_table.tlas_slots.next_index; ++ti)
    {
        u64 version_refcnt = self->gpu_sro_table.tlas_slots.version_refcnt_of_slot(ti);
        if (GpuResourcePool<>::get_refcnt(version_refcnt) > 0)
        {
            hatsune::TlasId id = {ti, GpuResourcePool<>::get_version(version_refcnt)};
            auto & slot = self->gpu_sro_table.tlas_slots.unsafe_get(id);
            auto & hot_data = self->gpu_sro_table.tlas_slots.unsafe_get_hot(id);
            if (hot_data.vk_acceleration_structure == nullptr)
            {
                continue;
            }

            report.total_aliased_tlas_device_memory_use += slot.info.size;

            report.tlas_list.push_back({id, slot.info.size});
        }
    }

    for (u32 bli = 0; bli < self->gpu_sro_table.blas_slots.next_index; ++bli)
    {
        u64 version_refcnt = self->gpu_sro_table.blas_slots.version_refcnt_of_slot(bli);
        if (GpuResourcePool<>::get_refcnt(version_refcnt) > 0)
        {
            hatsune::BlasId id = {bli, GpuResourcePool<>::get_version(version_refcnt)};
            auto & slot = self->gpu_sro_table.blas_slots.unsafe_get(id);
            auto & hot_slot = self->gpu_sro_table.blas_slots.unsafe_get_hot(id);
            if (hot_slot.vk_acceleration_structure == nullptr)
            {
                continue;
            }

            report.total_aliased_blas_device_memory_use += slot.info.size;

            report.blas_list.push_back({id, slot.info.size});
        }
    }

    for (auto * block : mem_blocks)
    {
        MemoryBlock handle;
        block->inc_refcnt();
        handle.object = block;
        report.total_memory_block_device_memory_use += block->alloc_info.size;
        report.memory_block_list.push_back({std::move(handle), block->alloc_info.size});
    }

    report.total_device_memory_use =
        report.total_buffer_device_memory_use +
        report.total_image_device_memory_use +
        report.total_memory_block_device_memory_use;

    return report;
}

auto Device::buffer_memory_requirements(BufferInfo const & info) const -> MemoryRequirements
{
    auto * self = object;
    VkBufferCreateInfo const vk_buffer_create_info{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .pNext = nullptr,
        .flags = {},
        .size = static_cast<VkDeviceSize>(info.size),
        .usage = create_buffer_use_flags(self),
        .sharingMode = resource_sharing_mode(self),
        .queueFamilyIndexCount = self->valid_vk_queue_type_count, // Buffers are always shared across all queues.
        .pQueueFamilyIndices = self->valid_vk_queue_families.data(),
    };
    VkDeviceBufferMemoryRequirements buffer_requirement_info{
        .sType = VK_STRUCTURE_TYPE_DEVICE_BUFFER_MEMORY_REQUIREMENTS,
        .pNext = {},
        .pCreateInfo = &vk_buffer_create_info,
    };
    VkMemoryRequirements2 mem_requirements = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2,
        .pNext = {},
        .memoryRequirements = {},
    };
    vkGetDeviceBufferMemoryRequirements(self->vk_device, &buffer_requirement_info, &mem_requirements);
    auto const & req = mem_requirements.memoryRequirements;
    return {req.size, req.alignment, req.memoryTypeBits};
}

auto Device::image_memory_requirements(ImageInfo const & info) const -> MemoryRequirements
{
    auto * self = object;
    VkImageCreateInfo vk_image_create_info = initialize_image_create_info_from_image_info(self, info);
    VkDeviceImageMemoryRequirements image_requirement_info{
        .sType = VK_STRUCTURE_TYPE_DEVICE_IMAGE_MEMORY_REQUIREMENTS,
        .pNext = {},
        .pCreateInfo = &vk_image_create_info,
        .planeAspect = static_cast<VkImageAspectFlagBits>(infer_aspect_from_format(info.format)),
    };
    VkMemoryRequirements2 mem_requirements{
        .sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2,
        .pNext = {},
        .memoryRequirements = {},
    };
    vkGetDeviceImageMemoryRequirements(self->vk_device, &image_requirement_info, &mem_requirements);
    auto const & req = mem_requirements.memoryRequirements;
    return {req.size, req.alignment, req.memoryTypeBits};
}

static auto build_sizes(ImplDevice const & device, BuildAccelerationStructuresInfo const & info) -> AccelerationStructureBuildSizesInfo
{
    if ((device.properties.implicit_features & ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE) == ImplicitFeatureFlagBits::NONE)
        check_result(BackendResult::INVALID_WITHOUT_ENABLING_RAY_TRACING, "acceleration structures not enabled");
    AccelerationStructureBuildBatch const batch{device, info};
    VkAccelerationStructureBuildSizesInfoKHR sizes{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    device.vkGetAccelerationStructureBuildSizesKHR(device.vk_device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                                   batch.builds.data(), batch.primitive_counts.data(), &sizes);
    return {.acceleration_structure_size = sizes.accelerationStructureSize,
            .update_scratch_size = sizes.updateScratchSize,
            .build_scratch_size = sizes.buildScratchSize};
}

auto Device::tlas_build_sizes(TlasBuildInfo const & info) -> AccelerationStructureBuildSizesInfo
{
    return build_sizes(*object, {.tlas_build_infos = {&info, 1}});
}

auto Device::blas_build_sizes(BlasBuildInfo const & info) -> AccelerationStructureBuildSizesInfo
{
    return build_sizes(*object, {.blas_build_infos = {&info, 1}});
}

static auto create_image_view_helper(ImplDevice * self, ImageViewInfo const & info, ImageViewId & out_id) -> BackendResult
{
    BackendResult result = BackendResult::SUCCESS;

    if (!self->gpu_sro_table.image_slots.is_id_valid(info.image))
    {
        return BackendResult::INVALID_IMAGE_ID;
    }

    auto slot_opt = self->gpu_sro_table.image_slots.try_create_slot();
    if (!slot_opt.has_value())
    {
        return BackendResult::EXCEEDED_MAX_IMAGE_VIEWS;
    }
    auto [id, image_slot, hot_data] = slot_opt.value();
    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            if (image_slot.view_slot.vk_image_view)
            {
                vkDestroyImageView(self->vk_device, image_slot.view_slot.vk_image_view, nullptr);
            }
            self->gpu_sro_table.image_slots.unsafe_destroy_zombie_slot(id);
        }
    };

    ImplImageSlot const & parent_image_slot = self->slot(info.image);

    /// --- Begin Validation ---

    if (info.slice.layer_count > 1)
    {
        bool const array_type = static_cast<VkImageViewType>(info.type) == VK_IMAGE_VIEW_TYPE_1D_ARRAY ||
                                static_cast<VkImageViewType>(info.type) == VK_IMAGE_VIEW_TYPE_2D_ARRAY ||
                                static_cast<VkImageViewType>(info.type) == VK_IMAGE_VIEW_TYPE_CUBE ||
                                static_cast<VkImageViewType>(info.type) == VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
        if (!array_type)
        {
            result = BackendResult::INVALID_IMAGE_VIEW_INFO;
        }
    }
    if (result != BackendResult::SUCCESS)
        return result;

    /// --- End Validation ---

    image_slot = {};
    auto & ret = image_slot.view_slot;
    ret.info = info;
    ImageMipArraySlice slice = self->validate_image_slice(ret.info.slice, ret.info.image);
    ret.info.slice = slice;
    VkImageViewCreateInfo const vk_image_view_create_info{
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .pNext = nullptr,
        .flags = {},
        .image = parent_image_slot.vk_image,
        .viewType = static_cast<VkImageViewType>(ret.info.type),
        .format = static_cast<VkFormat>(ret.info.format),
        .components = VkComponentMapping{
            .r = VK_COMPONENT_SWIZZLE_IDENTITY,
            .g = VK_COMPONENT_SWIZZLE_IDENTITY,
            .b = VK_COMPONENT_SWIZZLE_IDENTITY,
            .a = VK_COMPONENT_SWIZZLE_IDENTITY,
        },
        .subresourceRange = make_subresource_range(slice, parent_image_slot.aspect_flags),
    };
    result = static_cast<BackendResult>(vkCreateImageView(self->vk_device, &vk_image_view_create_info, nullptr, &ret.vk_image_view));
    if (result != BackendResult::SUCCESS)
        return BackendResult::FAILED_TO_CREATE_IMAGE_VIEW;
    self->name_object(VK_OBJECT_TYPE_IMAGE_VIEW, std::bit_cast<u64>(ret.vk_image_view), ret.info.name);

    {
        result = self->gpu_sro_table.write_image(id.index, vk_image_view_create_info, parent_image_slot.info.usage);
        if (result != BackendResult::SUCCESS)
            return result;
        out_id = {id.index, id.version};
    }
    return result;
}

static auto create_sampler_helper(ImplDevice * self, SamplerInfo const & info, SamplerId & out_id) -> BackendResult
{
    BackendResult result = BackendResult::SUCCESS;
    /// --- Begin Validation ---

    if (static_cast<VkFilter>(info.mipmap_filter) == VK_FILTER_CUBIC_IMG)
    {
        return BackendResult::INVALID_SAMPLER_INFO;
    }

    /// --- End Validation ---
    auto slot_opt = self->gpu_sro_table.sampler_slots.try_create_slot();
    if (!slot_opt.has_value())
    {
        return BackendResult::EXCEEDED_MAX_SAMPLERS;
    }
    auto [id, ret, hot_data] = slot_opt.value();
    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            if (ret.vk_sampler)
            {
                vkDestroySampler(self->vk_device, ret.vk_sampler, nullptr);
            }
            self->gpu_sro_table.sampler_slots.unsafe_destroy_zombie_slot(id);
        }
    };

    ret.info = info;

    VkSamplerReductionModeCreateInfo vk_sampler_reduction_mode_create_info{
        .sType = VK_STRUCTURE_TYPE_SAMPLER_REDUCTION_MODE_CREATE_INFO,
        .pNext = nullptr,
        .reductionMode = static_cast<VkSamplerReductionMode>(ret.info.reduction_mode),
    };

    VkSamplerCreateInfo const vk_sampler_create_info{
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .pNext = &vk_sampler_reduction_mode_create_info,
        .flags = {},
        .magFilter = static_cast<VkFilter>(ret.info.magnification_filter),
        .minFilter = static_cast<VkFilter>(ret.info.minification_filter),
        .mipmapMode = static_cast<VkSamplerMipmapMode>(ret.info.mipmap_filter),
        .addressModeU = static_cast<VkSamplerAddressMode>(ret.info.address_mode_u),
        .addressModeV = static_cast<VkSamplerAddressMode>(ret.info.address_mode_v),
        .addressModeW = static_cast<VkSamplerAddressMode>(ret.info.address_mode_w),
        .mipLodBias = ret.info.mip_lod_bias,
        .anisotropyEnable = static_cast<VkBool32>(ret.info.enable_anisotropy),
        .maxAnisotropy = ret.info.max_anisotropy,
        .compareEnable = static_cast<VkBool32>(ret.info.enable_compare),
        .compareOp = static_cast<VkCompareOp>(ret.info.compare_op),
        .minLod = ret.info.min_lod,
        .maxLod = ret.info.max_lod,
        .borderColor = static_cast<VkBorderColor>(ret.info.border_color),
        .unnormalizedCoordinates = static_cast<VkBool32>(ret.info.enable_unnormalized_coordinates),
    };

    result = static_cast<BackendResult>(vkCreateSampler(self->vk_device, &vk_sampler_create_info, nullptr, &ret.vk_sampler));
    if (result != BackendResult::SUCCESS)
        return BackendResult::FAILED_TO_CREATE_SAMPLER;

    self->name_object(VK_OBJECT_TYPE_SAMPLER, std::bit_cast<u64>(ret.vk_sampler), ret.info.name);

    {
        result = self->gpu_sro_table.write_sampler(id.index, vk_sampler_create_info);
        if (result != BackendResult::SUCCESS)
            return result;
    }
    out_id = {id.index, id.version};
    return result;
}

auto Device::create_buffer(BufferInfo const & info) -> BufferId
{
    BufferId id;
    check_result(object->create_buffer(info, id), "failed to create buffer");
    return id;
}

auto Device::create_buffer_from_memory_block(MemoryBlockBufferInfo const & info) -> BufferId
{
    auto * block = checked_handle(object, info.memory_block);
    BufferId id;
    check_result(object->create_buffer(info.buffer_info, id, block, info.offset), "failed to create buffer from memory block");
    return id;
}

auto Device::create_image(ImageInfo const & info) -> ImageId
{
    ImageId id;
    check_result(create_image_helper(object, info, id, nullptr, 0), "failed to create image");
    return id;
}

auto Device::create_image_from_memory_block(MemoryBlockImageInfo const & info) -> ImageId
{
    auto * block = checked_handle(object, info.memory_block);
    ImageId id;
    check_result(create_image_helper(object, info.image_info, id, block, info.offset), "failed to create image from memory block");
    return id;
}

auto Device::create_image_view(ImageViewInfo const & info) -> ImageViewId
{
    ImageViewId id;
    check_result(create_image_view_helper(object, info, id), "failed to create image_view");
    return id;
}

auto Device::create_sampler(SamplerInfo const & info) -> SamplerId
{
    SamplerId id;
    check_result(create_sampler_helper(object, info, id), "failed to create sampler");
    return id;
}

auto Device::create_blas(BlasInfo const & info) -> BlasId
{
    BlasId id;
    check_result(create_acceleration_structure(object, object->gpu_sro_table.blas_slots,
        VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, info, id), "failed to create BLAS");
    return id;
}

auto Device::create_blas_from_buffer(BufferBlasInfo const & info) -> BlasId
{
    BlasId id;
    check_result(create_acceleration_structure(object, object->gpu_sro_table.blas_slots,
        VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, info.blas_info, id, BufferOffsetPair{info.buffer, info.offset}), "failed to create BLAS");
    return id;
}

auto Device::create_blas_from_memory_block(MemoryBlockBlasInfo const & info) -> BlasId
{
    BlasId id;
    check_result(create_acceleration_structure(object, object->gpu_sro_table.blas_slots,
        VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, info.blas_info, id, {}, checked_handle(object, info.memory_block), info.offset), "failed to create BLAS");
    return id;
}

auto Device::create_tlas(TlasInfo const & info) -> TlasId
{
    TlasId id;
    check_result(create_acceleration_structure(object, object->gpu_sro_table.tlas_slots,
        VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, info, id), "failed to create TLAS");
    return id;
}

auto Device::create_tlas_from_buffer(BufferTlasInfo const & info) -> TlasId
{
    TlasId id;
    check_result(create_acceleration_structure(object, object->gpu_sro_table.tlas_slots,
        VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, info.tlas_info, id, BufferOffsetPair{info.buffer, info.offset}), "failed to create TLAS");
    return id;
}

auto Device::create_tlas_from_memory_block(MemoryBlockTlasInfo const & info) -> TlasId
{
    TlasId id;
    check_result(create_acceleration_structure(object, object->gpu_sro_table.tlas_slots,
        VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, info.tlas_info, id, {}, checked_handle(object, info.memory_block), info.offset), "failed to create TLAS");
    return id;
}

template <typename Id, typename Pool>
static auto release_resource(ImplDevice & device, Pool & pool, Id id, void (ImplDevice::*retire)(Id), BackendResult invalid) -> BackendResult
{
    auto const result = pool.try_dec_refcnt(id);
    if (result == TryDecRefcntResult::ERROR_INVALID_ID)
        return invalid;
    if (result == TryDecRefcntResult::SUCCESS_REFCOUNT_ZERO)
        (device.*retire)(id);
    return BackendResult::SUCCESS;
}

auto ImplDevice::release(BufferId id) -> BackendResult
{
    return release_resource(*this, gpu_sro_table.buffer_slots, id, &ImplDevice::zombify_buffer, BackendResult::INVALID_BUFFER_ID);
}

auto ImplDevice::release(ImageId id) -> BackendResult
{
    return release_resource(*this, gpu_sro_table.image_slots, id, &ImplDevice::zombify_image, BackendResult::INVALID_IMAGE_ID);
}

auto ImplDevice::release(ImageViewId id) -> BackendResult
{
    return release_resource(*this, gpu_sro_table.image_slots, id, &ImplDevice::zombify_image_view, BackendResult::INVALID_IMAGE_VIEW_ID);
}

auto ImplDevice::release(SamplerId id) -> BackendResult
{
    return release_resource(*this, gpu_sro_table.sampler_slots, id, &ImplDevice::zombify_sampler, BackendResult::INVALID_SAMPLER_ID);
}

auto ImplDevice::release(BlasId id) -> BackendResult
{
    return release_resource(*this, gpu_sro_table.blas_slots, id, &ImplDevice::zombify_blas, BackendResult::INVALID_BLAS_ID);
}

auto ImplDevice::release(TlasId id) -> BackendResult
{
    return release_resource(*this, gpu_sro_table.tlas_slots, id, &ImplDevice::zombify_tlas, BackendResult::INVALID_TLAS_ID);
}

auto Device::inc_refcnt_buffer(BufferId id) -> bool { return object->gpu_sro_table.buffer_slots.try_inc_refcnt(id); }
void Device::destroy_buffer(BufferId id) { check_result(object->release(id), "invalid buffer id"); }
auto Device::is_buffer_id_valid(BufferId id) const -> bool { return object->gpu_sro_table.buffer_slots.is_id_valid(id); }

auto Device::buffer_info(BufferId id) const -> std::optional<BufferInfo>
{
    std::shared_lock lock{object->gpu_sro_table.lifetime_lock};
    if (!is_buffer_id_valid(id))
        return {};
    return object->slot(id).info;
}

auto Device::buffer_device_address(BufferId id) const -> std::optional<DeviceAddress>
{
    if (auto const * data = object->gpu_sro_table.buffer_slots.safe_get_hot(id))
        return data->device_address;
    return {};
}

auto Device::inc_refcnt_image(ImageId id) -> bool { return object->gpu_sro_table.image_slots.try_inc_refcnt(id); }
void Device::destroy_image(ImageId id) { check_result(object->release(id), "invalid image id"); }
auto Device::is_image_id_valid(ImageId id) const -> bool { return object->gpu_sro_table.image_slots.is_id_valid(id); }

auto Device::image_info(ImageId id) const -> std::optional<ImageInfo>
{
    std::shared_lock lock{object->gpu_sro_table.lifetime_lock};
    if (!is_image_id_valid(id))
        return {};
    return object->slot(id).info;
}

auto Device::inc_refcnt_image_view(ImageViewId id) -> bool { return object->gpu_sro_table.image_slots.try_inc_refcnt(id); }
void Device::destroy_image_view(ImageViewId id) { check_result(object->release(id), "invalid image_view id"); }
auto Device::is_image_view_id_valid(ImageViewId id) const -> bool { return object->gpu_sro_table.image_slots.is_id_valid(id); }

auto Device::image_view_info(ImageViewId id) const -> std::optional<ImageViewInfo>
{
    std::shared_lock lock{object->gpu_sro_table.lifetime_lock};
    if (!is_image_view_id_valid(id))
        return {};
    return object->slot(id).info;
}

auto Device::inc_refcnt_sampler(SamplerId id) -> bool { return object->gpu_sro_table.sampler_slots.try_inc_refcnt(id); }
void Device::destroy_sampler(SamplerId id) { check_result(object->release(id), "invalid sampler id"); }
auto Device::is_sampler_id_valid(SamplerId id) const -> bool { return object->gpu_sro_table.sampler_slots.is_id_valid(id); }

auto Device::sampler_info(SamplerId id) const -> std::optional<SamplerInfo>
{
    std::shared_lock lock{object->gpu_sro_table.lifetime_lock};
    if (!is_sampler_id_valid(id))
        return {};
    return object->slot(id).info;
}

auto Device::inc_refcnt_blas(BlasId id) -> bool { return object->gpu_sro_table.blas_slots.try_inc_refcnt(id); }
void Device::destroy_blas(BlasId id) { check_result(object->release(id), "invalid blas id"); }
auto Device::is_blas_id_valid(BlasId id) const -> bool { return object->gpu_sro_table.blas_slots.is_id_valid(id); }

auto Device::blas_info(BlasId id) const -> std::optional<BlasInfo>
{
    std::shared_lock lock{object->gpu_sro_table.lifetime_lock};
    if (!is_blas_id_valid(id))
        return {};
    return object->slot(id).info;
}

auto Device::blas_device_address(BlasId id) const -> std::optional<DeviceAddress>
{
    if (auto const * data = object->gpu_sro_table.blas_slots.safe_get_hot(id))
        return data->device_address;
    return {};
}

auto Device::inc_refcnt_tlas(TlasId id) -> bool { return object->gpu_sro_table.tlas_slots.try_inc_refcnt(id); }
void Device::destroy_tlas(TlasId id) { check_result(object->release(id), "invalid tlas id"); }
auto Device::is_tlas_id_valid(TlasId id) const -> bool { return object->gpu_sro_table.tlas_slots.is_id_valid(id); }

auto Device::tlas_info(TlasId id) const -> std::optional<TlasInfo>
{
    std::shared_lock lock{object->gpu_sro_table.lifetime_lock};
    if (!is_tlas_id_valid(id))
        return {};
    return object->slot(id).info;
}

auto Device::tlas_device_address(TlasId id) const -> std::optional<DeviceAddress>
{
    if (auto const * data = object->gpu_sro_table.tlas_slots.safe_get_hot(id))
        return data->device_address;
    return {};
}

auto Device::buffer_host_address(BufferId id) const -> std::optional<std::byte *>
{
    auto const * data = object->gpu_sro_table.buffer_slots.safe_get_hot(id);
    if (!data || !data->host_address)
        return {};
    return static_cast<std::byte *>(data->host_address);
}

auto Device::buffer_device_address_to_buffer(DeviceAddress address) -> std::optional<BufferOffsetPair>
{
    std::shared_lock lock{object->gpu_sro_table.lifetime_lock};
    auto const & slots = object->gpu_sro_table.buffer_slots;
    for (u32 i = 0; i < slots.next_index; ++i)
    {
        auto const state = slots.version_refcnt_of_slot(i);
        if (!GpuResourcePool<>::get_refcnt(state))
            continue;
        BufferId const id{i, GpuResourcePool<>::get_version(state)};
        auto const base = object->hot_slot(id).device_address;
        if (address >= base && address - base < object->slot(id).info.size)
            return BufferOffsetPair{id, address - base};
    }
    return {};
}

auto ImplDevice::wait_idle() -> BackendResult
{
    auto * self = this;
    for (u32 queue_i = 0; queue_i < static_cast<u32>(self->queues.size()); ++queue_i)
    {
        if (self->queues[queue_i].vk_queue != VK_NULL_HANDLE)
        {
            self->queues[queue_i].mtx.lock();
        }
    }

    auto result = static_cast<BackendResult>(vkDeviceWaitIdle(self->vk_device));

    for (u32 reverse_i = static_cast<u32>(self->queues.size()); reverse_i > 0; --reverse_i)
    {
        u32 const queue_i = reverse_i - 1;
        if (self->queues[queue_i].vk_queue != VK_NULL_HANDLE)
        {
            self->queues[queue_i].mtx.unlock();
        }
    }

    if (result != BackendResult::SUCCESS)
        return result;
    return result;
}

void Device::wait_idle() { check_result(object->wait_idle(), "failed to wait for device idle"); }
void Device::collect_garbage() { check_result(object->collect_garbage(), "failed to collect garbage"); }
auto Device::info() const -> DeviceInfo const & { return object->info; }
auto Device::properties() const -> DeviceProperties const & { return object->properties; }

auto Device::get_calibrated_timestamps() const -> CalibratedTimestamps
{
    auto * self = object;
    if (!self->vkGetCalibratedTimestampsKHR)
        check_result(BackendResult::ERROR_FEATURE_NOT_PRESENT, "calibrated timestamps not supported");
    std::array<VkCalibratedTimestampInfoKHR, 2> const infos = {
        VkCalibratedTimestampInfoKHR{.sType = VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_KHR, .pNext = nullptr, .timeDomain = VK_TIME_DOMAIN_DEVICE_KHR},
        VkCalibratedTimestampInfoKHR{.sType = VK_STRUCTURE_TYPE_CALIBRATED_TIMESTAMP_INFO_KHR, .pNext = nullptr, .timeDomain = self->calibrated_host_time_domain},
    };
    std::array<u64, 2> timestamps = {};
    u64 deviation{};
    check_result(static_cast<BackendResult>(self->vkGetCalibratedTimestampsKHR(self->vk_device, 2, infos.data(), timestamps.data(), &deviation)),
                 "failed to get calibrated timestamps");
    return {.device_timestamp = timestamps[0], .host_timestamp = timestamps[1], .max_deviation = deviation};
}

auto ImplDevice::collect_garbage() -> BackendResult
{
    auto * self = this;
    std::unique_lock lifetime_lock{self->gpu_sro_table.lifetime_lock};
    std::unique_lock lock{self->zombies_mtx};
    std::unique_lock command_pools_lock{self->commands.mtx};

    u64 min_pending_device_timeline_value_of_all_queues = 0;
    auto result = self->oldest_pending_submit_index(min_pending_device_timeline_value_of_all_queues);
    if (result != BackendResult::SUCCESS)
        return result;

    auto check_and_cleanup_gpu_resources = [&](auto & zombies, auto const & cleanup_fn)
    {
        while (!zombies.empty())
        {
            auto & [timeline_value, object] = zombies.back();

            if (timeline_value >= min_pending_device_timeline_value_of_all_queues)
            {
                break;
            }

            cleanup_fn(object);
            zombies.pop_back();
        }
    };
    // Retire acceleration structures before their storage buffers and memory blocks.
    check_and_cleanup_gpu_resources(
        self->tlas_zombies,
        [&](auto id)
        {
            self->cleanup_tlas(id);
        });
    check_and_cleanup_gpu_resources(
        self->blas_zombies,
        [&](auto id)
        {
            self->cleanup_blas(id);
        });
    check_and_cleanup_gpu_resources(
        self->buffer_zombies,
        [&](auto id)
        {
            self->cleanup_buffer(id);
        });
    check_and_cleanup_gpu_resources(
        self->image_view_zombies,
        [&](auto id)
        {
            self->cleanup_image_view(id);
        });
    check_and_cleanup_gpu_resources(
        self->image_zombies,
        [&](auto id)
        {
            self->cleanup_image(id);
        });
    check_and_cleanup_gpu_resources(
        self->sampler_zombies,
        [&](auto id)
        {
            self->cleanup_sampler(id);
        });
    check_and_cleanup_gpu_resources(
        self->pipeline_zombies,
        [&](auto & pipeline_zombie)
        {
            for (auto shader : pipeline_zombie.shader_objects)
                if (shader)
                    self->vkDestroyShaderEXT(self->vk_device, shader, nullptr);
            if (pipeline_zombie.vk_pipeline)
                vkDestroyPipeline(self->vk_device, pipeline_zombie.vk_pipeline, nullptr);
        });
    check_and_cleanup_gpu_resources(
        self->semaphore_zombies,
        [&](auto & semaphore_zombie)
        {
            vkDestroySemaphore(self->vk_device, semaphore_zombie.vk_semaphore, nullptr);
        });
    check_and_cleanup_gpu_resources(
        self->split_barrier_zombies,
        [&](auto & split_barrier_zombie)
        {
            vkDestroyEvent(self->vk_device, split_barrier_zombie.vk_event, nullptr);
        });
    check_and_cleanup_gpu_resources(
        self->timeline_query_pool_zombies,
        [&](auto & timeline_query_pool_zombie)
        {
            vkDestroyQueryPool(self->vk_device, timeline_query_pool_zombie.vk_timeline_query_pool, nullptr);
        });
    check_and_cleanup_gpu_resources(
        self->memory_block_zombies,
        [&](auto & memory_block_zombie)
        {
            vmaFreeMemory(self->vma_allocator, memory_block_zombie.allocation);
        });
    check_and_cleanup_gpu_resources(
        self->command_zombies,
        [&](auto & cmd_arena)
        {
            // Will error when pool reset failed. That is a unrecoverable error, we do not need to return it.
            // In the future it would still be nice to return this if we refactor the callback hell here.
            [[maybe_unused]] auto result = self->commands.retire_arena(self->vk_device, cmd_arena, &command_pools_lock);
        });
    return BackendResult::SUCCESS;
}

// --- End API Functions ---

// --- Begin Internal Functions ---

auto ImplDevice::initialize(ImplInstance * instance, DeviceInfo const & info, ImplPhysicalDevice const & physical_device, DeviceProperties const & properties, ImplDevice * out_device) -> BackendResult
{
    HATSUNE_PROFILE_SCOPE(__FUNCTION__);
    using namespace hatsune;
    BackendResult result = {};

    // Set properties and feature variables:
    auto self = out_device;
    self->vk_physical_device = physical_device.vk_handle;
    self->properties = properties;
    self->instance = instance;
    self->info = info;

    DescriptorHeapLayout heap_layout = {};
    result = heap_layout.plan(instance, self->info);
    if (result != BackendResult::SUCCESS)
        return result;

    // Queue Selection and Verification
    u32 vk_queue_request_count = {};
    std::array<VkDeviceQueueCreateInfo, 3> queues_ci = {};
    std::array<f32, std::max(MAX_COMPUTE_QUEUE_COUNT, MAX_TRANSFER_QUEUE_COUNT)> queue_priorities = {0.0f, 0.0f, 0.0f, 0.0f};
    struct QueueRequest
    {
        u32 vk_family_index;
        u32 count;
    };
    std::array<QueueRequest, 3> vk_queue_requests = {};
    {
        u32 queue_type_props_count = 0;
        std::vector<VkQueueFamilyProperties> queue_props;
        vkGetPhysicalDeviceQueueFamilyProperties(self->vk_physical_device, &queue_type_props_count, nullptr);
        queue_props.resize(queue_type_props_count);
        vkGetPhysicalDeviceQueueFamilyProperties(self->vk_physical_device, &queue_type_props_count, queue_props.data());
        std::vector<VkBool32> supports_present;
        supports_present.resize(queue_type_props_count);

        // SELECT QUEUE FAMILIES
        for (u32 i = 0; i < queue_type_props_count; i++)
        {
            bool const supports_graphics = queue_props[i].queueFlags & VK_QUEUE_GRAPHICS_BIT;
            bool const supports_compute = queue_props[i].queueFlags & VK_QUEUE_COMPUTE_BIT;
            bool const supports_transfer = queue_props[i].queueFlags & VK_QUEUE_TRANSFER_BIT;
            if (self->queue_families[static_cast<u32>(QueueType::MAIN)].vk_index == ~0u && supports_graphics && supports_compute && supports_transfer)
            {
                self->queue_families[static_cast<u32>(QueueType::MAIN)].vk_index = i;
                self->queue_families[static_cast<u32>(QueueType::MAIN)].queue_count = 1;
                self->queue_families[static_cast<u32>(QueueType::MAIN)].vk_queue_type_index = i;
                self->valid_vk_queue_families[self->valid_vk_queue_type_count++] = i;
                vk_queue_requests[vk_queue_request_count++] = QueueRequest{i, 1};
            }
            if (self->queue_families[static_cast<u32>(QueueType::COMPUTE)].vk_index == ~0u && !supports_graphics && supports_compute && supports_transfer)
            {
                self->queue_families[static_cast<u32>(QueueType::COMPUTE)].vk_index = i;
                self->queue_families[static_cast<u32>(QueueType::COMPUTE)].queue_count = std::min(queue_props[i].queueCount, MAX_COMPUTE_QUEUE_COUNT);
                self->queue_families[static_cast<u32>(QueueType::COMPUTE)].vk_queue_type_index = i;
                self->valid_vk_queue_families[self->valid_vk_queue_type_count++] = i;
                vk_queue_requests[vk_queue_request_count++] = QueueRequest{i, self->queue_families[static_cast<u32>(QueueType::COMPUTE)].queue_count};
            }
            if (self->queue_families[static_cast<u32>(QueueType::TRANSFER)].vk_index == ~0u && !supports_graphics && !supports_compute && supports_transfer)
            {
                self->queue_families[static_cast<u32>(QueueType::TRANSFER)].vk_index = i;
                self->queue_families[static_cast<u32>(QueueType::TRANSFER)].queue_count = std::min(queue_props[i].queueCount, MAX_TRANSFER_QUEUE_COUNT);
                self->queue_families[static_cast<u32>(QueueType::TRANSFER)].vk_queue_type_index = i;
                self->valid_vk_queue_families[self->valid_vk_queue_type_count++] = i;
                vk_queue_requests[vk_queue_request_count++] = QueueRequest{i, self->queue_families[static_cast<u32>(QueueType::TRANSFER)].queue_count};
            }
        }

        if (self->queue_families[static_cast<u32>(QueueType::MAIN)].vk_index == ~0u)
        {
            result = BackendResult::ERROR_NO_GRAPHICS_QUEUE_FOUND;
        }
        if (result != BackendResult::SUCCESS)
            return result;

        for (u32 type = 0; type < vk_queue_request_count; ++type)
        {
            queues_ci[type] = VkDeviceQueueCreateInfo{
                .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .queueFamilyIndex = vk_queue_requests[type].vk_family_index,
                .queueCount = vk_queue_requests[type].count,
                .pQueuePriorities = queue_priorities.data(),
            };
        };
    }

    PhysicalDeviceFeaturesStruct enabled_features = {};
    enabled_features.initialize(physical_device.extensions);
    fill_create_features(enabled_features, properties.implicit_features, info.explicit_features);

    VkDeviceCreateInfo const device_ci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pNext = &enabled_features.physical_device_features_2,
        .flags = {},
        .queueCreateInfoCount = static_cast<u32>(vk_queue_request_count),
        .pQueueCreateInfos = queues_ci.data(),
        .enabledLayerCount = 0,
        .ppEnabledLayerNames = nullptr,
        .enabledExtensionCount = physical_device.extensions.extension_name_list_size,
        .ppEnabledExtensionNames = physical_device.extensions.extension_name_list,
        .pEnabledFeatures = nullptr,
    };
    {
        HATSUNE_PROFILE_SCOPE("vkCreateDevice");
        result = static_cast<BackendResult>(vkCreateDevice(self->vk_physical_device, &device_ci, nullptr, &self->vk_device));
    }
    if (result != BackendResult::SUCCESS)
        return result;
    defer
    {
        if (result != BackendResult::SUCCESS && self->vk_device)
        {
            vkDestroyDevice(self->vk_device, nullptr);
        }
    };

    // Queue initialization:
    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            for (auto & queue : self->queues)
            {
                queue.cleanup(self->vk_device);
            }
        }
    };
    for (u32 i = 0; i < self->queues.size(); ++i)
    {
        if (self->queues[i].queue_index >= self->queue_families[static_cast<u32>(self->queues[i].type)].queue_count)
        {
            continue;
        }
        auto const vk_queue_type = self->queue_families[static_cast<u32>(self->queues[i].type)].vk_index;
        self->queues[i].vk_queue_type_index = vk_queue_type;
        result = self->queues[i].initialize(self->vk_device);
        if (result != BackendResult::SUCCESS)
            return result;
    }

    // Query ext function pointers
    {
        // VK_EXT_shader_object exposes the dynamic state commands without separately
        // enabling the legacy extended dynamic state feature families.
        auto load = [&](auto & fn, char const * name)
        {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(vkGetDeviceProcAddr(self->vk_device, name));
            if (!fn)
                result = BackendResult::ERROR_EXTENSION_NOT_PRESENT;
        };
        load(self->vkCreateShadersEXT, "vkCreateShadersEXT");
        load(self->vkDestroyShaderEXT, "vkDestroyShaderEXT");
        load(self->vkCmdBindShadersEXT, "vkCmdBindShadersEXT");
        load(self->vkCmdSetVertexInputEXT, "vkCmdSetVertexInputEXT");
        load(self->vkCmdSetPatchControlPointsEXT, "vkCmdSetPatchControlPointsEXT");
        load(self->vkCmdSetTessellationDomainOriginEXT, "vkCmdSetTessellationDomainOriginEXT");
        load(self->vkCmdSetPolygonModeEXT, "vkCmdSetPolygonModeEXT");
        load(self->vkCmdSetDepthClampEnableEXT, "vkCmdSetDepthClampEnableEXT");
        if (properties.implicit_features & ImplicitFeatureFlagBits::CONSERVATIVE_RASTERIZATION)
        {
            load(self->vkCmdSetConservativeRasterizationModeEXT, "vkCmdSetConservativeRasterizationModeEXT");
            load(self->vkCmdSetExtraPrimitiveOverestimationSizeEXT, "vkCmdSetExtraPrimitiveOverestimationSizeEXT");
        }
        if (properties.implicit_features & ImplicitFeatureFlagBits::LINE_RASTERIZATION)
        {
            load(self->vkCmdSetLineRasterizationModeEXT, "vkCmdSetLineRasterizationModeEXT");
            load(self->vkCmdSetLineStippleEnableEXT, "vkCmdSetLineStippleEnableEXT");
        }
        load(self->vkCmdSetAlphaToCoverageEnableEXT, "vkCmdSetAlphaToCoverageEnableEXT");
        load(self->vkCmdSetAlphaToOneEnableEXT, "vkCmdSetAlphaToOneEnableEXT");
        load(self->vkCmdSetLogicOpEnableEXT, "vkCmdSetLogicOpEnableEXT");
        load(self->vkCmdSetColorBlendEnableEXT, "vkCmdSetColorBlendEnableEXT");
        load(self->vkCmdSetColorBlendEquationEXT, "vkCmdSetColorBlendEquationEXT");
        load(self->vkCmdSetColorWriteMaskEXT, "vkCmdSetColorWriteMaskEXT");
        load(self->vkCmdSetRasterizationSamplesEXT, "vkCmdSetRasterizationSamplesEXT");
        load(self->vkCmdSetSampleMaskEXT, "vkCmdSetSampleMaskEXT");
        if (result != BackendResult::SUCCESS)
            return result;

        if ((self->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE)
        {
            self->vkSetDebugUtilsObjectNameEXT = r_cast<PFN_vkSetDebugUtilsObjectNameEXT>(vkGetDeviceProcAddr(self->vk_device, "vkSetDebugUtilsObjectNameEXT"));
            self->vkCmdBeginDebugUtilsLabelEXT = r_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(vkGetDeviceProcAddr(self->vk_device, "vkCmdBeginDebugUtilsLabelEXT"));
            self->vkCmdEndDebugUtilsLabelEXT = r_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(vkGetDeviceProcAddr(self->vk_device, "vkCmdEndDebugUtilsLabelEXT"));
        }

        if (properties.implicit_features & ImplicitFeatureFlagBits::PRESENT_WAIT)
        {
            self->vkWaitForPresentKHR = r_cast<PFN_vkWaitForPresentKHR>(vkGetDeviceProcAddr(self->vk_device, "vkWaitForPresentKHR"));
        }

        if (properties.implicit_features & ImplicitFeatureFlagBits::CALIBRATED_TIMESTAMPS)
        {
            // KHR and EXT versions share the same signature, prefer KHR when available.
            bool const khr = physical_device.extensions.extensions_present[PhysicalDeviceExtensionsStruct::physical_device_calibrated_timestamps_khr];
            auto const vkGetPhysicalDeviceCalibrateableTimeDomains = r_cast<PFN_vkGetPhysicalDeviceCalibrateableTimeDomainsKHR>(
                vkGetInstanceProcAddr(self->instance->vk_instance, khr ? "vkGetPhysicalDeviceCalibrateableTimeDomainsKHR" : "vkGetPhysicalDeviceCalibrateableTimeDomainsEXT"));
#if defined(_WIN32)
            self->calibrated_host_time_domain = VK_TIME_DOMAIN_QUERY_PERFORMANCE_COUNTER_KHR;
#else
            self->calibrated_host_time_domain = VK_TIME_DOMAIN_CLOCK_MONOTONIC_KHR;
#endif
            u32 domain_count = 0;
            std::vector<VkTimeDomainKHR> domains = {};
            if (vkGetPhysicalDeviceCalibrateableTimeDomains != nullptr &&
                vkGetPhysicalDeviceCalibrateableTimeDomains(self->vk_physical_device, &domain_count, nullptr) == VK_SUCCESS)
            {
                domains.resize(domain_count);
                vkGetPhysicalDeviceCalibrateableTimeDomains(self->vk_physical_device, &domain_count, domains.data());
                domains.resize(domain_count);
            }
            bool const has_device_domain = std::find(domains.begin(), domains.end(), VK_TIME_DOMAIN_DEVICE_KHR) != domains.end();
            bool const has_host_domain = std::find(domains.begin(), domains.end(), self->calibrated_host_time_domain) != domains.end();
            if (has_device_domain && has_host_domain)
            {
                self->vkGetCalibratedTimestampsKHR = r_cast<PFN_vkGetCalibratedTimestampsKHR>(
                    vkGetDeviceProcAddr(self->vk_device, khr ? "vkGetCalibratedTimestampsKHR" : "vkGetCalibratedTimestampsEXT"));
            }
            if (self->vkGetCalibratedTimestampsKHR == nullptr)
            {
                self->properties.implicit_features &= ~ImplicitFeatureFlagBits::CALIBRATED_TIMESTAMPS;
            }
        }

        if (properties.implicit_features & ImplicitFeatureFlagBits::MESH_SHADER)
        {
            self->vkCmdDrawMeshTasksEXT = r_cast<PFN_vkCmdDrawMeshTasksEXT>(vkGetDeviceProcAddr(self->vk_device, "vkCmdDrawMeshTasksEXT"));
            self->vkCmdDrawMeshTasksIndirectEXT = r_cast<PFN_vkCmdDrawMeshTasksIndirectEXT>(vkGetDeviceProcAddr(self->vk_device, "vkCmdDrawMeshTasksIndirectEXT"));
            self->vkCmdDrawMeshTasksIndirectCountEXT = r_cast<PFN_vkCmdDrawMeshTasksIndirectCountEXT>(vkGetDeviceProcAddr(self->vk_device, "vkCmdDrawMeshTasksIndirectCountEXT"));
        }

        if (properties.implicit_features & ImplicitFeatureFlagBits::ACCELERATION_STRUCTURE)
        {
            self->vkGetAccelerationStructureBuildSizesKHR = r_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(vkGetDeviceProcAddr(self->vk_device, "vkGetAccelerationStructureBuildSizesKHR"));
            self->vkCreateAccelerationStructureKHR = r_cast<PFN_vkCreateAccelerationStructureKHR>(vkGetDeviceProcAddr(self->vk_device, "vkCreateAccelerationStructureKHR"));
            self->vkDestroyAccelerationStructureKHR = r_cast<PFN_vkDestroyAccelerationStructureKHR>(vkGetDeviceProcAddr(self->vk_device, "vkDestroyAccelerationStructureKHR"));
            self->vkCmdWriteAccelerationStructuresPropertiesKHR = r_cast<PFN_vkCmdWriteAccelerationStructuresPropertiesKHR>(vkGetDeviceProcAddr(self->vk_device, "vkCmdWriteAccelerationStructuresPropertiesKHR"));
            self->vkCmdBuildAccelerationStructuresKHR = r_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(vkGetDeviceProcAddr(self->vk_device, "vkCmdBuildAccelerationStructuresKHR"));
            self->vkGetAccelerationStructureDeviceAddressKHR = r_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(vkGetDeviceProcAddr(self->vk_device, "vkGetAccelerationStructureDeviceAddressKHR"));
        }

        if (properties.implicit_features & ImplicitFeatureFlagBits::RAY_TRACING_PIPELINE)
        {
            self->vkCreateRayTracingPipelinesKHR = r_cast<PFN_vkCreateRayTracingPipelinesKHR>(vkGetDeviceProcAddr(self->vk_device, "vkCreateRayTracingPipelinesKHR"));
            self->vkCmdTraceRaysKHR = r_cast<PFN_vkCmdTraceRaysKHR>(vkGetDeviceProcAddr(self->vk_device, "vkCmdTraceRaysKHR"));
            self->vkCmdTraceRaysIndirectKHR = r_cast<PFN_vkCmdTraceRaysIndirectKHR>(vkGetDeviceProcAddr(self->vk_device, "vkCmdTraceRaysIndirectKHR"));
            self->vkGetRayTracingShaderGroupHandlesKHR = r_cast<PFN_vkGetRayTracingShaderGroupHandlesKHR>(vkGetDeviceProcAddr(self->vk_device, "vkGetRayTracingShaderGroupHandlesKHR"));
        }

        if (properties.implicit_features & ImplicitFeatureFlagBits::HOST_IMAGE_COPY)
        {
            self->vkTransitionImageLayoutEXT = r_cast<PFN_vkTransitionImageLayoutEXT>(vkGetDeviceProcAddr(self->vk_device, "vkTransitionImageLayoutEXT"));
            self->vkCopyMemoryToImageEXT = r_cast<PFN_vkCopyMemoryToImageEXT>(vkGetDeviceProcAddr(self->vk_device, "vkCopyMemoryToImageEXT"));
            self->vkCopyImageToMemoryEXT = r_cast<PFN_vkCopyImageToMemoryEXT>(vkGetDeviceProcAddr(self->vk_device, "vkCopyImageToMemoryEXT"));
        }
    }

    VkCommandPool init_cmd_pool = {};
    VkCommandBuffer init_cmd_buffer = {};
    VkCommandPoolCreateInfo const vk_command_pool_create_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .pNext = nullptr,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = self->get_queue(QUEUE_MAIN).vk_queue_type_index,
    };

    result = static_cast<BackendResult>(vkCreateCommandPool(self->vk_device, &vk_command_pool_create_info, nullptr, &init_cmd_pool));
    if (result != BackendResult::SUCCESS)
        return result;
    defer
    {
        // Should always be destroyed at end of function!
        if (init_cmd_pool)
        {
            vkDestroyCommandPool(self->vk_device, init_cmd_pool, nullptr);
        }
    };

    VkCommandBufferAllocateInfo const vk_command_buffer_allocate_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .pNext = nullptr,
        .commandPool = init_cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };

    result = static_cast<BackendResult>(vkAllocateCommandBuffers(self->vk_device, &vk_command_buffer_allocate_info, &init_cmd_buffer));
    if (result != BackendResult::SUCCESS)
        return result;

    VkCommandBufferBeginInfo const vk_command_buffer_begin_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .pNext = nullptr,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        .pInheritanceInfo = {},
    };
    result = static_cast<BackendResult>(vkBeginCommandBuffer(init_cmd_buffer, &vk_command_buffer_begin_info));
    if (result != BackendResult::SUCCESS)
        return result;

    VmaVulkanFunctions const vma_vulkan_functions{
        .vkGetInstanceProcAddr = vkGetInstanceProcAddr,
        .vkGetDeviceProcAddr = vkGetDeviceProcAddr,
        .vkGetPhysicalDeviceProperties = {},
        .vkGetPhysicalDeviceMemoryProperties = {},
        .vkAllocateMemory = {},
        .vkFreeMemory = {},
        .vkMapMemory = {},
        .vkUnmapMemory = {},
        .vkFlushMappedMemoryRanges = {},
        .vkInvalidateMappedMemoryRanges = {},
        .vkBindBufferMemory = {},
        .vkBindImageMemory = {},
        .vkGetBufferMemoryRequirements = {},
        .vkGetImageMemoryRequirements = {},
        .vkCreateBuffer = {},
        .vkDestroyBuffer = {},
        .vkCreateImage = {},
        .vkDestroyImage = {},
        .vkCmdCopyBuffer = {},
#if VMA_DEDICATED_ALLOCATION || VMA_VULKAN_VERSION >= 1001000
        .vkGetBufferMemoryRequirements2KHR = {},
        .vkGetImageMemoryRequirements2KHR = {},
#endif
#if VMA_BIND_MEMORY2 || VMA_VULKAN_VERSION >= 1001000
        .vkBindBufferMemory2KHR = {},
        .vkBindImageMemory2KHR = {},
#endif
#if VMA_MEMORY_BUDGET || VMA_VULKAN_VERSION >= 1001000
        .vkGetPhysicalDeviceMemoryProperties2KHR = {},
#endif
#if VMA_VULKAN_VERSION >= 1003000
        .vkGetDeviceBufferMemoryRequirements = {},
        .vkGetDeviceImageMemoryRequirements = {},
#endif
    };

    VmaAllocatorCreateInfo const vma_allocator_create_info{
        .flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
        .physicalDevice = self->vk_physical_device,
        .device = self->vk_device,
        .preferredLargeHeapBlockSize = 0, // Sets it to lib internal default (256MiB).
        .pAllocationCallbacks = nullptr,
        .pDeviceMemoryCallbacks = nullptr,
        .pHeapSizeLimit = nullptr,
        .pVulkanFunctions = &vma_vulkan_functions,
        .instance = self->instance->vk_instance,
        .vulkanApiVersion = VK_API_VERSION_1_4,
        .pTypeExternalMemoryHandleTypes = {},
    };

    result = static_cast<BackendResult>(vmaCreateAllocator(&vma_allocator_create_info, &self->vma_allocator));
    if (result != BackendResult::SUCCESS)
        return result;

    // Bulk on-error defer for coming initializations:
    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            if (self->gpu_sro_table.allocator)
                self->gpu_sro_table.cleanup();
            if (self->vk_null_buffer)
            {
                vmaDestroyBuffer(self->vma_allocator, self->vk_null_buffer, self->vk_null_buffer_vma_allocation);
            }
            if (self->vk_null_image_view)
            {
                vkDestroyImageView(self->vk_device, self->vk_null_image_view, nullptr);
            }
            if (self->vk_null_image)
            {
                vmaDestroyImage(self->vma_allocator, self->vk_null_image, self->vk_null_image_vma_allocation);
            }
            if (self->vk_null_sampler)
            {
                vkDestroySampler(self->vk_device, self->vk_null_sampler, nullptr);
            }
            if (self->buffer_device_address_buffer)
            {
                vmaDestroyBuffer(self->vma_allocator, self->buffer_device_address_buffer, self->buffer_device_address_buffer_allocation);
            }
            // Must come last, everything above is allocated from it.
            if (self->vma_allocator)
            {
                vmaDestroyAllocator(self->vma_allocator);
            }
        }
    };

    // Create null resources:
    {
        auto buffer_data = std::array<u8, 4>{0xff, 0x00, 0xff, 0xff};

        VkBufferCreateInfo const null_buffer_buffer_create_info{
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .flags = {},
            .size = sizeof(u8) * 4,
            .usage = create_buffer_use_flags(self),
            .sharingMode = resource_sharing_mode(self),
            .queueFamilyIndexCount = self->valid_vk_queue_type_count,
            .pQueueFamilyIndices = self->valid_vk_queue_families.data(),
        };

        VmaAllocationInfo vma_allocation_info = {};

        auto vma_allocation_flags = static_cast<VmaAllocationCreateFlags>(
            VMA_ALLOCATION_CREATE_MAPPED_BIT |
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT);

        VmaAllocationCreateInfo const null_buffer_allocation_create_info{
            .flags = vma_allocation_flags,
            .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
            .requiredFlags = {},
            .preferredFlags = {},
            .memoryTypeBits = std::numeric_limits<u32>::max(),
            .pool = nullptr,
            .pUserData = nullptr,
            .priority = 0.5f,
        };

        result = static_cast<BackendResult>(vmaCreateBuffer(self->vma_allocator, &null_buffer_buffer_create_info, &null_buffer_allocation_create_info, &self->vk_null_buffer, &self->vk_null_buffer_vma_allocation, &vma_allocation_info));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_NULL_BUFFER;
        VkBufferDeviceAddressInfo const null_address_info{.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, .buffer = self->vk_null_buffer};
        self->null_buffer_address = vkGetBufferDeviceAddress(self->vk_device, &null_address_info);

        if ((self->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE)
        {
            VkDebugUtilsObjectNameInfoEXT const buffer_name_info{
                .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
                .pNext = nullptr,
                .objectType = VK_OBJECT_TYPE_BUFFER,
                .objectHandle = std::bit_cast<uint64_t>(self->vk_null_buffer),
                .pObjectName = "hatsune null_buffer",
            };
            self->vkSetDebugUtilsObjectNameEXT(self->vk_device, &buffer_name_info);
        }

        *static_cast<decltype(buffer_data) *>(vma_allocation_info.pMappedData) = buffer_data;

        auto image_info = ImageInfo{
            .dimensions = 2,
            .format = Format::R8G8B8A8_UNORM,
            .size = {1, 1, 1},
            .mip_level_count = 1,
            .array_layer_count = 1,
            .sample_count = 1,
            .usage = ImageUsageFlagBits::SHADER_SAMPLED | ImageUsageFlagBits::SHADER_STORAGE | ImageUsageFlagBits::TRANSFER_DST,
            .memory_flags = {},
        };
        VkImageCreateInfo const vk_image_create_info = initialize_image_create_info_from_image_info(
            self, image_info);

        VmaAllocationCreateInfo const null_img_allocation_create_info{
            .flags = {},
            .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
            .requiredFlags = {},
            .preferredFlags = {},
            .memoryTypeBits = std::numeric_limits<u32>::max(),
            .pool = nullptr,
            .pUserData = nullptr,
            .priority = 0.5f,
        };

        result = static_cast<BackendResult>(vmaCreateImage(self->vma_allocator, &vk_image_create_info, &null_img_allocation_create_info, &self->vk_null_image, &self->vk_null_image_vma_allocation, nullptr));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_NULL_IMAGE;

        if ((self->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE)
        {
            VkDebugUtilsObjectNameInfoEXT const image_name_info{
                .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
                .pNext = nullptr,
                .objectType = VK_OBJECT_TYPE_IMAGE,
                .objectHandle = std::bit_cast<uint64_t>(self->vk_null_image),
                .pObjectName = "hatsune null_image",
            };
            self->vkSetDebugUtilsObjectNameEXT(self->vk_device, &image_name_info);
        }

        VkImageViewCreateInfo const vk_image_view_create_info{
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .pNext = nullptr,
            .flags = {},
            .image = self->vk_null_image,
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = static_cast<VkFormat>(image_info.format),
            .components = VkComponentMapping{
                .r = VK_COMPONENT_SWIZZLE_IDENTITY,
                .g = VK_COMPONENT_SWIZZLE_IDENTITY,
                .b = VK_COMPONENT_SWIZZLE_IDENTITY,
                .a = VK_COMPONENT_SWIZZLE_IDENTITY,
            },
            .subresourceRange = {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = image_info.mip_level_count,
                .baseArrayLayer = 0,
                .layerCount = image_info.array_layer_count,
            },
        };

        result = static_cast<BackendResult>(vkCreateImageView(self->vk_device, &vk_image_view_create_info, nullptr, &self->vk_null_image_view));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_NULL_IMAGE_VIEW;
        self->null_view = vk_image_view_create_info;

        if ((self->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE)
        {
            VkDebugUtilsObjectNameInfoEXT const image_name_info{
                .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
                .pNext = nullptr,
                .objectType = VK_OBJECT_TYPE_IMAGE_VIEW,
                .objectHandle = std::bit_cast<uint64_t>(self->vk_null_image_view),
                .pObjectName = "hatsune null_image_view",
            };
            self->vkSetDebugUtilsObjectNameEXT(self->vk_device, &image_name_info);
        }

        VkImageMemoryBarrier vk_image_mem_barrier = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .pNext = {},
            .srcAccessMask = VK_ACCESS_HOST_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .oldLayout = {},
            .newLayout = VK_IMAGE_LAYOUT_GENERAL,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = self->vk_null_image,
            .subresourceRange = {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
        };
        vkCmdPipelineBarrier(init_cmd_buffer, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, {}, {}, {}, {}, {}, 1, &vk_image_mem_barrier);
        VkBufferImageCopy const vk_buffer_image_copy{
            .bufferOffset = 0u,
            .bufferRowLength = 0u,
            .bufferImageHeight = 0u,
            .imageSubresource = {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .mipLevel = 0,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
            .imageOffset = VkOffset3D{0, 0, 0},
            .imageExtent = VkExtent3D{1, 1, 1},
        };
        vkCmdCopyBufferToImage(init_cmd_buffer, self->vk_null_buffer, self->vk_null_image, VK_IMAGE_LAYOUT_GENERAL, 1, &vk_buffer_image_copy);
        vk_image_mem_barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        vk_image_mem_barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
        vk_image_mem_barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL,
        vk_image_mem_barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL,
        vk_image_mem_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        vk_image_mem_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        vkCmdPipelineBarrier(init_cmd_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, {}, {}, {}, {}, {}, 1, &vk_image_mem_barrier);

        VkSamplerCreateInfo const vk_sampler_create_info{
            .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .pNext = nullptr,
            .flags = {},
            .magFilter = VkFilter::VK_FILTER_LINEAR,
            .minFilter = VkFilter::VK_FILTER_LINEAR,
            .mipmapMode = VkSamplerMipmapMode::VK_SAMPLER_MIPMAP_MODE_LINEAR,
            .addressModeU = VkSamplerAddressMode::VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeV = VkSamplerAddressMode::VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .addressModeW = VkSamplerAddressMode::VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
            .mipLodBias = 0.0f,
            .anisotropyEnable = VK_FALSE,
            .maxAnisotropy = 0,
            .compareEnable = VK_FALSE,
            .compareOp = VkCompareOp::VK_COMPARE_OP_ALWAYS,
            .minLod = 0,
            .maxLod = 0,
            .borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK,
            .unnormalizedCoordinates = VK_FALSE,
        };
        result = static_cast<BackendResult>(vkCreateSampler(self->vk_device, &vk_sampler_create_info, nullptr, &self->vk_null_sampler));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_NULL_SAMPLER;
        self->null_sampler = vk_sampler_create_info;

        if ((self->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE)
        {
            VkDebugUtilsObjectNameInfoEXT const sampler_name_info{
                .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
                .pNext = nullptr,
                .objectType = VK_OBJECT_TYPE_SAMPLER,
                .objectHandle = std::bit_cast<uint64_t>(self->vk_null_sampler),
                .pObjectName = "hatsune null_sampler",
            };
            self->vkSetDebugUtilsObjectNameEXT(self->vk_device, &sampler_name_info);
        }

        VkBufferUsageFlags const usage_flags =
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
            VK_BUFFER_USAGE_TRANSFER_DST_BIT |
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

        VkBufferCreateInfo const bda_buffer_create_info{
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .pNext = nullptr,
            .flags = {},
            .size = self->info.max_allowed_buffers * sizeof(u64),
            .usage = usage_flags,
            .sharingMode = resource_sharing_mode(self),
            .queueFamilyIndexCount = self->valid_vk_queue_type_count, // Buffers are always shared across all queues.
            .pQueueFamilyIndices = self->valid_vk_queue_families.data(),
        };

        VmaAllocationCreateInfo const bda_allocation_create_info{
            .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
            .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
            .requiredFlags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            .preferredFlags = {},
            .memoryTypeBits = std::numeric_limits<u32>::max(),
            .pool = nullptr,
            .pUserData = nullptr,
            .priority = 0.5f,
        };

        VmaAllocationInfo bda_allocation_vma_allocation_info = {};
        result = static_cast<BackendResult>(vmaCreateBuffer(self->vma_allocator, &bda_buffer_create_info, &bda_allocation_create_info, &self->buffer_device_address_buffer, &self->buffer_device_address_buffer_allocation, &bda_allocation_vma_allocation_info));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_CREATE_BDA_BUFFER;

        self->buffer_device_address_buffer_host_ptr = static_cast<u64 *>(bda_allocation_vma_allocation_info.pMappedData);
    }

    // Set debug names:
    if ((self->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE && !self->info.name.view().empty())
    {
        VkDebugUtilsObjectNameInfoEXT const device_name_info{
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
            .pNext = nullptr,
            .objectType = VK_OBJECT_TYPE_DEVICE,
            .objectHandle = std::bit_cast<uint64_t>(self->vk_device),
            .pObjectName = self->info.name.c_str(),
        };
        self->vkSetDebugUtilsObjectNameEXT(self->vk_device, &device_name_info);

        VkDebugUtilsObjectNameInfoEXT const device_buffer_device_address_buffer_name_info{
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
            .pNext = nullptr,
            .objectType = VK_OBJECT_TYPE_BUFFER,
            .objectHandle = std::bit_cast<uint64_t>(self->buffer_device_address_buffer),
            .pObjectName = self->info.name.c_str(),
        };
        self->vkSetDebugUtilsObjectNameEXT(self->vk_device, &device_buffer_device_address_buffer_name_info);

        for (auto & queue : self->queues)
        {
            if (queue.vk_queue)
            {
                std::string name = {"[Hatsune] Queue "};
                name += to_string(static_cast<QueueType>(queue.type));

                VkDebugUtilsObjectNameInfoEXT const queue_name_info{
                    .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
                    .pNext = nullptr,
                    .objectType = VK_OBJECT_TYPE_QUEUE,
                    .objectHandle = std::bit_cast<uint64_t>(queue.vk_queue),
                    .pObjectName = name.data(),
                };
                self->vkSetDebugUtilsObjectNameEXT(self->vk_device, &queue_name_info);

                std::string timeline_name = {"[Hatsune] Queue timeline semaphore "};
                timeline_name += to_string(static_cast<QueueType>(queue.type));

                VkDebugUtilsObjectNameInfoEXT const timeline_semaphore_name_info{
                    .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
                    .pNext = nullptr,
                    .objectType = VK_OBJECT_TYPE_SEMAPHORE,
                    .objectHandle = std::bit_cast<uint64_t>(queue.gpu_queue_local_timeline),
                    .pObjectName = timeline_name.data(),
                };
                self->vkSetDebugUtilsObjectNameEXT(self->vk_device, &timeline_semaphore_name_info);
            }
        }
    }

    result = self->gpu_sro_table.initialize(self, heap_layout);
    if (result != BackendResult::SUCCESS)
        return result;

    result = static_cast<BackendResult>(vkEndCommandBuffer(init_cmd_buffer));
    if (result != BackendResult::SUCCESS)
        return BackendResult::FAILED_TO_SUBMIT_DEVICE_INIT_COMMANDS;

    // Submit initial commands to set up the hatsune device.
    VkCommandBufferSubmitInfo const init_commands{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = init_cmd_buffer,
    };
    VkSubmitInfo2 const init_submit{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &init_commands,
    };
    {
        HATSUNE_PROFILE_SCOPE("vkQueueSubmit2");
        result = static_cast<BackendResult>(vkQueueSubmit2(self->get_queue(QUEUE_MAIN).vk_queue, 1, &init_submit, VK_NULL_HANDLE));
        if (result != BackendResult::SUCCESS)
            return BackendResult::FAILED_TO_SUBMIT_DEVICE_INIT_COMMANDS;
    }

    // Wait for commands in from the init cmd list to complete.
    result = static_cast<BackendResult>(vkDeviceWaitIdle(self->vk_device));
    if (result != BackendResult::SUCCESS)
        return BackendResult::FAILED_TO_SUBMIT_DEVICE_INIT_COMMANDS;

    return BackendResult::SUCCESS;
}

auto ImplDevice::validate_image_slice(ImageMipArraySlice const & slice, ImageId image) -> ImageMipArraySlice
{
    if (slice.level_count == std::numeric_limits<u32>::max() || slice.level_count == 0)
    {
        auto & image_info = this->slot(image).info;
        return ImageMipArraySlice{
            .base_mip_level = 0,
            .level_count = image_info.mip_level_count,
            .base_array_layer = 0,
            .layer_count = image_info.array_layer_count,
        };
    }
    else
    {
        return slice;
    }
}

auto ImplDevice::validate_image_slice(ImageMipArraySlice const & slice, ImageViewId image_view) -> ImageMipArraySlice
{
    if (slice.level_count == std::numeric_limits<u32>::max() || slice.level_count == 0)
    {
        return this->slot(image_view).info.slice;
    }
    else
    {
        return slice;
    }
}

auto ImplDevice::new_swapchain_image(VkImage swapchain_image, VkFormat format, u32 index, ImageUsageFlags usage, ImageInfo const & image_info, ImageId * out) -> BackendResult
{
    BackendResult result = BackendResult::SUCCESS;

    auto slot_opt = this->gpu_sro_table.image_slots.try_create_slot();
    if (!slot_opt.has_value())
    {
        return BackendResult::EXCEEDED_MAX_IMAGES;
    }
    auto [id, ret, hot_data] = slot_opt.value();
    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            if (ret.view_slot.vk_image_view)
                vkDestroyImageView(vk_device, ret.view_slot.vk_image_view, nullptr);
            gpu_sro_table.image_slots.unsafe_destroy_zombie_slot(id);
        }
    };

    ret.vk_image = swapchain_image;
    ret.view_slot.info = ImageViewInfo{
        .type = static_cast<ImageViewType>(image_info.dimensions - 1),
        .format = image_info.format,
        .image = std::bit_cast<ImageId>(id),
        .slice = ImageMipArraySlice{
            .base_mip_level = 0,
            .level_count = image_info.mip_level_count,
            .base_array_layer = 0,
            .layer_count = image_info.array_layer_count,
        },
        .name = image_info.name,
    };
    ret.aspect_flags = infer_aspect_from_format(image_info.format);

    VkImageViewCreateInfo const view_ci{
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .image = swapchain_image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .components = {
            .r = VK_COMPONENT_SWIZZLE_IDENTITY,
            .g = VK_COMPONENT_SWIZZLE_IDENTITY,
            .b = VK_COMPONENT_SWIZZLE_IDENTITY,
            .a = VK_COMPONENT_SWIZZLE_IDENTITY,
        },
        .subresourceRange = {
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        },
    };
    ret.swapchain_image_index = static_cast<i32>(index);

    ret.info = image_info;
    result = static_cast<BackendResult>(vkCreateImageView(vk_device, &view_ci, nullptr, &ret.view_slot.vk_image_view));
    if (result != BackendResult::SUCCESS)
        return result;

    this->name_object(VK_OBJECT_TYPE_IMAGE, std::bit_cast<u64>(ret.vk_image), image_info.name);
    this->name_object(VK_OBJECT_TYPE_IMAGE_VIEW, std::bit_cast<u64>(ret.view_slot.vk_image_view), image_info.name);

    {
        result = gpu_sro_table.write_image(id.index, view_ci, usage);
        if (result != BackendResult::SUCCESS)
            return result;
    }

    *out = std::bit_cast<ImageId>(id);

    return result;
}

void ImplDevice::name_object(VkObjectType type, u64 handle, SmallString const & name) const
{
    if ((instance->info.flags & InstanceFlagBits::DEBUG_UTILS) == InstanceFlagBits::NONE || name.view().empty())
        return;
    VkDebugUtilsObjectNameInfoEXT const label{
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
        .objectType = type,
        .objectHandle = handle,
        .pObjectName = name.c_str(),
    };
    vkSetDebugUtilsObjectNameEXT(vk_device, &label);
}

void ImplDevice::cleanup_buffer(BufferId id)
{
    auto gid = id;
    ImplBufferSlot const & buffer_slot = this->gpu_sro_table.buffer_slots.unsafe_get(gid);
    ImplBufferSlot::HotData const & hot_data = this->gpu_sro_table.buffer_slots.unsafe_get_hot(gid);
    this->buffer_device_address_buffer_host_ptr[gid.index] = 0;
    {
        [[maybe_unused]] auto const reset = gpu_sro_table.write_buffer(gid.index, null_buffer_address, 4);
        HATSUNE_ASSERT(reset == BackendResult::SUCCESS, "Failed to reset descriptor");
    }
    if (buffer_slot.opt_memory_block != nullptr)
    {
        vkDestroyBuffer(this->vk_device, hot_data.vk_buffer, {});
    }
    else
    {
        vmaDestroyBuffer(this->vma_allocator, hot_data.vk_buffer, buffer_slot.vma_allocation);
    }
    gpu_sro_table.buffer_slots.unsafe_destroy_zombie_slot(id);
}

void ImplDevice::cleanup_image(ImageId id)
{
    auto gid = id;
    ImplImageSlot const & image_slot = gpu_sro_table.image_slots.unsafe_get(gid);
    {
        [[maybe_unused]] auto const reset = gpu_sro_table.write_image(gid.index, null_view, image_slot.info.usage);
        HATSUNE_ASSERT(reset == BackendResult::SUCCESS, "Failed to reset descriptor");
    }
    vkDestroyImageView(vk_device, image_slot.view_slot.vk_image_view, nullptr);
    if (image_slot.swapchain_image_index == NOT_OWNED_BY_SWAPCHAIN)
    {
        if (image_slot.opt_memory_block != nullptr)
        {
            vkDestroyImage(this->vk_device, image_slot.vk_image, {});
        }
        else
        {
            vmaDestroyImage(this->vma_allocator, image_slot.vk_image, image_slot.vma_allocation);
        }
    }
    gpu_sro_table.image_slots.unsafe_destroy_zombie_slot(id);
}

void ImplDevice::cleanup_image_view(ImageViewId id)
{
    HATSUNE_ASSERT(gpu_sro_table.image_slots.unsafe_get(id).vk_image == VK_NULL_HANDLE, "can not destroy default image view of image");
    ImplImageViewSlot const & image_slot = gpu_sro_table.image_slots.unsafe_get(id).view_slot;
    {
        [[maybe_unused]] auto const reset = gpu_sro_table.write_image(id.index, null_view, ImageUsageFlagBits::SHADER_STORAGE | ImageUsageFlagBits::SHADER_SAMPLED);
        HATSUNE_ASSERT(reset == BackendResult::SUCCESS, "Failed to reset descriptor");
    }
    vkDestroyImageView(vk_device, image_slot.vk_image_view, nullptr);
    gpu_sro_table.image_slots.unsafe_destroy_zombie_slot(id);
}

void ImplDevice::cleanup_sampler(SamplerId id)
{
    ImplSamplerSlot const & sampler_slot = this->gpu_sro_table.sampler_slots.unsafe_get(id);
    {
        [[maybe_unused]] auto const reset = gpu_sro_table.write_sampler(id.index, null_sampler);
        HATSUNE_ASSERT(reset == BackendResult::SUCCESS, "Failed to reset descriptor");
    }
    vkDestroySampler(this->vk_device, sampler_slot.vk_sampler, nullptr);
    gpu_sro_table.sampler_slots.unsafe_destroy_zombie_slot(id);
}

void ImplDevice::cleanup_tlas(TlasId id)
{
    ImplTlasSlot::HotData const & hot_data = this->gpu_sro_table.tlas_slots.unsafe_get_hot(id);
    this->vkDestroyAccelerationStructureKHR(this->vk_device, hot_data.vk_acceleration_structure, nullptr);
    gpu_sro_table.tlas_slots.unsafe_destroy_zombie_slot(id);
}

void ImplDevice::cleanup_blas(BlasId id)
{
    ImplBlasSlot::HotData const & hot_data = this->gpu_sro_table.blas_slots.unsafe_get_hot(id);
    this->vkDestroyAccelerationStructureKHR(this->vk_device, hot_data.vk_acceleration_structure, nullptr);
    gpu_sro_table.blas_slots.unsafe_destroy_zombie_slot(id);
}

auto ImplDevice::slot(BufferId buffer) const -> ImplBufferSlot const &
{
    return gpu_sro_table.buffer_slots.unsafe_get(buffer);
}

auto ImplDevice::slot(ImageId image) const -> ImplImageSlot const &
{
    return gpu_sro_table.image_slots.unsafe_get(image);
}

auto ImplDevice::slot(ImageViewId image_view) const -> ImplImageViewSlot const &
{
    return gpu_sro_table.image_slots.unsafe_get(image_view).view_slot;
}

auto ImplDevice::slot(SamplerId sampler) const -> ImplSamplerSlot const &
{
    return gpu_sro_table.sampler_slots.unsafe_get(sampler);
}

auto ImplDevice::slot(TlasId tlas) const -> ImplTlasSlot const &
{
    return gpu_sro_table.tlas_slots.unsafe_get(tlas);
}

auto ImplDevice::slot(BlasId blas) const -> ImplBlasSlot const &
{
    return gpu_sro_table.blas_slots.unsafe_get(blas);
}

auto ImplDevice::hot_slot(BufferId buffer) const -> ImplBufferSlot::HotData const &
{
    return gpu_sro_table.buffer_slots.unsafe_get_hot(buffer);
}

auto ImplDevice::hot_slot(ImageId image) const -> ImplImageSlot::HotData const &
{
    return gpu_sro_table.image_slots.unsafe_get_hot(image);
}

auto ImplDevice::hot_slot(ImageViewId image_view) const -> ImplImageViewSlot::HotData const &
{
    return gpu_sro_table.image_slots.unsafe_get_hot(image_view);
}

auto ImplDevice::hot_slot(SamplerId sampler) const -> ImplSamplerSlot::HotData const &
{
    return gpu_sro_table.sampler_slots.unsafe_get_hot(sampler);
}

auto ImplDevice::hot_slot(TlasId tlas) const -> ImplTlasSlot::HotData const &
{
    return gpu_sro_table.tlas_slots.unsafe_get_hot(tlas);
}

auto ImplDevice::hot_slot(BlasId blas) const -> ImplBlasSlot::HotData const &
{
    return gpu_sro_table.blas_slots.unsafe_get_hot(blas);
}

void ImplDevice::zero_ref_callback(ImplHandle const * handle)
{
    auto self = const_cast<ImplDevice *>(static_cast<ImplDevice const *>(handle));
    [[maybe_unused]] auto result = self->wait_idle();
    HATSUNE_ASSERT(result == BackendResult::SUCCESS, "failed to wait idle");
    result = self->collect_garbage();
    HATSUNE_ASSERT(result == BackendResult::SUCCESS, "failed to wait idle");
    self->commands.cleanup(self->vk_device);
    vmaDestroyBuffer(self->vma_allocator, self->buffer_device_address_buffer, self->buffer_device_address_buffer_allocation);
    self->gpu_sro_table.cleanup();
    vkDestroySampler(self->vk_device, self->vk_null_sampler, nullptr);
    vkDestroyImageView(self->vk_device, self->vk_null_image_view, nullptr);
    vmaDestroyImage(self->vma_allocator, self->vk_null_image, self->vk_null_image_vma_allocation);
    vmaDestroyBuffer(self->vma_allocator, self->vk_null_buffer, self->vk_null_buffer_vma_allocation);
    vmaDestroyAllocator(self->vma_allocator);
    for (auto & queue : self->queues)
    {
        queue.cleanup(self->vk_device);
    }
    vkDestroyDevice(self->vk_device, nullptr);
    self->instance->dec_child_refcnt(
        ImplInstance::zero_ref_callback,
        self->instance);
    delete self;
}

template <typename T>
void retire_resource(ImplDevice * self, T id, auto & slots, auto & zombies)
{
    [[maybe_unused]] auto & slot = slots.unsafe_get(id);
    if constexpr (std::is_same_v<T, BufferId> || std::is_same_v<T, ImageId>)
    {
        if (slot.opt_memory_block != nullptr)
        {
            slot.opt_memory_block->dec_child_refcnt(
                ImplMemoryBlock::zero_ref_callback,
                self->instance);
        }
    }
    if constexpr (std::is_same_v<T, TlasId> || std::is_same_v<T, BlasId>)
    {
        if (slot.owns_buffer)
        {
            [[maybe_unused]] auto result = self->release(slot.buffer_id);
            HATSUNE_ASSERT(result == BackendResult::SUCCESS, "Acceleration structure owned buffer could not be destroyed.");
        }
    }
    u64 const submit_timeline_value = self->global_submit_timeline.load(std::memory_order::relaxed);
    {
        std::unique_lock const lock{self->zombies_mtx};
        zombies.push_front(std::pair{submit_timeline_value, id});
    }
}

void ImplDevice::zombify_buffer(BufferId id)
{
    retire_resource(this, id, gpu_sro_table.buffer_slots, this->buffer_zombies);
}

void ImplDevice::zombify_image(ImageId id)
{
    retire_resource(this, id, gpu_sro_table.image_slots, this->image_zombies);
}

void ImplDevice::zombify_image_view(ImageViewId id)
{
    retire_resource(this, id, gpu_sro_table.image_slots, this->image_view_zombies);
}

void ImplDevice::zombify_sampler(SamplerId id)
{
    retire_resource(this, id, gpu_sro_table.sampler_slots, this->sampler_zombies);
}

void ImplDevice::zombify_tlas(TlasId id)
{
    retire_resource(this, id, gpu_sro_table.tlas_slots, this->tlas_zombies);
}

void ImplDevice::zombify_blas(BlasId id)
{
    retire_resource(this, id, gpu_sro_table.blas_slots, this->blas_zombies);
}

void Device::copy_memory_to_image(MemoryToImageCopyInfo const & info)
{
    auto * self = object;
    if ((self->properties.implicit_features & ImplicitFeatureFlagBits::HOST_IMAGE_COPY) == ImplicitFeatureFlagBits::NONE)
    {
        check_result(BackendResult::ERROR_EXTENSION_NOT_PRESENT, "host image operation failed");
    }
    if (!self->gpu_sro_table.image_slots.is_id_valid(info.image))
    {
        check_result(BackendResult::INVALID_IMAGE_ID, "host image operation failed");
    }

    ImplImageSlot const & image = self->slot(info.image);
    VkMemoryToImageCopyEXT vk_memory_to_image_copy = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_TO_IMAGE_COPY_EXT,
        .pNext = nullptr,
        .pHostPointer = info.memory_ptr,
        .memoryRowLength = 0,
        .memoryImageHeight = 0,
        .imageSubresource = make_subresource_layers(info.image_slice, image.aspect_flags),
        .imageOffset = {info.image_offset.x, info.image_offset.y, info.image_offset.z},
        .imageExtent = {info.image_extent.x, info.image_extent.y, info.image_extent.z},
    };
    VkCopyMemoryToImageInfoEXT vk_memory_to_image_copy_ext = {
        .sType = VK_STRUCTURE_TYPE_COPY_MEMORY_TO_IMAGE_INFO_EXT,
        .pNext = nullptr,
        .flags = info.flags.data,
        .dstImage = image.vk_image,
        .dstImageLayout = VK_IMAGE_LAYOUT_GENERAL,
        .regionCount = 1,
        .pRegions = &vk_memory_to_image_copy,
    };
    auto result = static_cast<BackendResult>(self->vkCopyMemoryToImageEXT(self->vk_device, &vk_memory_to_image_copy_ext));
    check_result(result, "host image operation failed");
}

void Device::copy_image_to_memory(ImageToMemoryCopyInfo const & info)
{
    auto * self = object;
    if ((self->properties.implicit_features & ImplicitFeatureFlagBits::HOST_IMAGE_COPY) == ImplicitFeatureFlagBits::NONE)
    {
        check_result(BackendResult::ERROR_EXTENSION_NOT_PRESENT, "host image operation failed");
    }
    if (!self->gpu_sro_table.image_slots.is_id_valid(info.image))
    {
        check_result(BackendResult::INVALID_IMAGE_ID, "host image operation failed");
    }

    ImplImageSlot const & image = self->slot(info.image);
    VkImageToMemoryCopyEXT vk_image_to_memory_copy = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_TO_MEMORY_COPY_EXT,
        .pNext = nullptr,
        .pHostPointer = info.memory_ptr,
        .memoryRowLength = 0,
        .memoryImageHeight = 0,
        .imageSubresource = make_subresource_layers(info.image_slice, image.aspect_flags),
        .imageOffset = {info.image_offset.x, info.image_offset.y, info.image_offset.z},
        .imageExtent = {info.image_extent.x, info.image_extent.y, info.image_extent.z},
    };
    VkCopyImageToMemoryInfoEXT vk_image_to_memory_copy_ext = {
        .sType = VK_STRUCTURE_TYPE_COPY_IMAGE_TO_MEMORY_INFO_EXT,
        .pNext = nullptr,
        .flags = info.flags.data,
        .srcImage = image.vk_image,
        .srcImageLayout = VK_IMAGE_LAYOUT_GENERAL,
        .regionCount = 1,
        .pRegions = &vk_image_to_memory_copy,
    };
    auto result = static_cast<BackendResult>(self->vkCopyImageToMemoryEXT(self->vk_device, &vk_image_to_memory_copy_ext));
    check_result(result, "host image operation failed");
}

void Device::image_layout_operation(HostImageLayoutOperationInfo const & info)
{
    auto * self = object;
    if ((self->properties.implicit_features & ImplicitFeatureFlagBits::HOST_IMAGE_COPY) == ImplicitFeatureFlagBits::NONE)
    {
        check_result(BackendResult::ERROR_EXTENSION_NOT_PRESENT, "host image operation failed");
    }
    if (!self->gpu_sro_table.image_slots.is_id_valid(info.image))
    {
        check_result(BackendResult::INVALID_IMAGE_ID, "host image operation failed");
    }

    ImplImageSlot const & image_slot = self->slot(info.image);
    VkHostImageLayoutTransitionInfoEXT vk_host_image_layout_transition_info = {
        .sType = VK_STRUCTURE_TYPE_HOST_IMAGE_LAYOUT_TRANSITION_INFO_EXT,
        .pNext = nullptr,
        .image = image_slot.vk_image,
        .oldLayout = info.layout_operation == ImageLayoutOperation::TO_GENERAL ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL,
        .newLayout = info.layout_operation == ImageLayoutOperation::TO_PRESENT_SRC ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_GENERAL,
        .subresourceRange = make_subresource_range(image_slot.view_slot.info.slice, image_slot.aspect_flags),
    };
    auto result = static_cast<BackendResult>(self->vkTransitionImageLayoutEXT(self->vk_device, 1, &vk_host_image_layout_transition_info));
    check_result(result, "host image operation failed");
}

// --- End Internal Functions ---
