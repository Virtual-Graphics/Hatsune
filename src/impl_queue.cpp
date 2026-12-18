#include "impl_device.hpp"
#include "impl_swapchain.hpp"

#include <hatsune/profiling.hpp>
#include <memory_resource>

namespace hatsune
{
    auto ImplDevice::get_queue(Queue queue) -> ImplQueue &
    {
        auto const type = static_cast<u32>(queue.type);
        if (type >= queue_families.size() || queue.index >= queue_families[type].queue_count)
            check_result(DAXA_RESULT_ERROR_INVALID_QUEUE, "queue is not available on this device");
        auto & result = queues[queue_to_queue_index(queue)];
        if (!result.vk_queue)
            check_result(DAXA_RESULT_ERROR_INVALID_QUEUE, "queue is not initialized");
        return result;
    }

    auto Device::queue_count(QueueType queue_type) const -> u32
    {
        auto const type = static_cast<u32>(queue_type);
        if (type >= object->queue_families.size())
            check_result(DAXA_RESULT_ERROR_INVALID_QUEUE_TYPE, "invalid queue type");
        return object->queue_families[type].queue_count;
    }

    void Device::queue_wait_idle(Queue queue)
    {
        auto & target = object->get_queue(queue);
        std::unique_lock lock{target.mtx};
        check_result(static_cast<daxa_Result>(vkQueueWaitIdle(target.vk_queue)), "failed to wait for queue idle");
    }

    auto Device::latest_submit_index() const -> u64
    {
        return object->global_submit_timeline.load();
    }

    auto Device::latest_queue_submit_index(Queue queue) const -> u64
    {
        return object->get_queue(queue).latest_pending_submit_timeline_value.load();
    }

    auto ImplDevice::oldest_pending_submit_index(u64 & index) -> daxa_Result
    {
        index = std::numeric_limits<u64>::max();
        for (auto & queue : queues)
        {
            std::optional<u64> pending;
            auto const result = queue.get_oldest_pending_submit(vk_device, pending);
            if (result != DAXA_RESULT_SUCCESS)
                return result;
            if (pending)
                index = std::min(index, *pending);
        }
        return DAXA_RESULT_SUCCESS;
    }

    auto Device::oldest_pending_submit_index() const -> u64
    {
        u64 index = {};
        check_result(object->oldest_pending_submit_index(index), "failed to query pending submissions");
        return index;
    }

    auto Device::wait_on_submit(WaitOnSubmitInfo const & info) const -> bool
    {
        HATSUNE_PROFILE_SCOPE(__FUNCTION__);
        auto const & queue = object->get_queue(info.queue);
        VkSemaphoreWaitInfo const wait{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
            .semaphoreCount = 1,
            .pSemaphores = &queue.gpu_queue_local_timeline,
            .pValues = &info.queue_submit_index,
        };
        auto const result = static_cast<daxa_Result>(vkWaitSemaphores(object->vk_device, &wait, info.timeout));
        check_result(result, "failed to wait for queue submission", {DAXA_RESULT_SUCCESS, DAXA_RESULT_TIMEOUT});
        return result == DAXA_RESULT_SUCCESS;
    }

    namespace
    {
        auto checked_handle(ImplDevice const * device, auto const & handle)
        {
            auto * impl = handle.get();
            if (!impl || impl->device != device)
                check_result(DAXA_RESULT_ERROR_INVALID_POINTER_PARAMETER, "queue handle is empty or belongs to another device");
            return impl;
        }

        auto semaphore_info(VkSemaphore semaphore, u64 value = 0) -> VkSemaphoreSubmitInfo
        {
            return {
                .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
                .semaphore = semaphore,
                .value = value,
                .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            };
        }

        void validate_resources(Device const & device, ImplTransientCommandArena const & arena)
        {
            auto check = [&](auto const & ids, daxa_Result error)
            {
                for (auto id : ids)
                    if (!device.is_id_valid(id))
                        check_result(error, "command list references a destroyed resource");
            };
            check(arena.used_buffers, DAXA_RESULT_COMMAND_REFERENCES_INVALID_BUFFER_ID);
            check(arena.used_images, DAXA_RESULT_COMMAND_REFERENCES_INVALID_IMAGE_ID);
            check(arena.used_image_views, DAXA_RESULT_COMMAND_REFERENCES_INVALID_IMAGE_VIEW_ID);
            check(arena.used_samplers, DAXA_RESULT_COMMAND_REFERENCES_INVALID_SAMPLER_ID);
            check(arena.used_tlass, DAXA_RESULT_INVALID_TLAS_ID);
            check(arena.used_blass, DAXA_RESULT_INVALID_BLAS_ID);
        }

        void retire_resources(Device & device, ImplTransientCommandArena & arena)
        {
            for (auto [id, kind] : arena.deferred_destructions)
            {
                switch (kind)
                {
                case DEFERRED_DESTRUCTION_BUFFER_INDEX: device.destroy(std::bit_cast<BufferId>(id)); break;
                case DEFERRED_DESTRUCTION_IMAGE_INDEX: device.destroy(std::bit_cast<ImageId>(id)); break;
                case DEFERRED_DESTRUCTION_IMAGE_VIEW_INDEX: device.destroy(std::bit_cast<ImageViewId>(id)); break;
                case DEFERRED_DESTRUCTION_SAMPLER_INDEX: device.destroy(std::bit_cast<SamplerId>(id)); break;
                }
            }
            arena.deferred_destructions.clear();
        }
    } // namespace

    auto Device::submit_commands(CommandSubmitInfo const & info) -> u64
    {
        auto & queue = object->get_queue(info.queue);
        std::shared_lock lifetime_lock{object->gpu_sro_table.lifetime_lock};

        // Keep small submissions on the stack, but allow larger batches to spill to the heap.
        std::array<std::byte, 8192> storage;
        std::pmr::monotonic_buffer_resource scratch{storage.data(), storage.size()};
        std::pmr::vector<VkCommandBufferSubmitInfo> commands{&scratch};
        std::pmr::vector<VkSemaphoreSubmitInfo> waits{&scratch}, signals{&scratch};
        commands.reserve(info.command_lists.size());
        waits.reserve(info.wait_timeline_semaphores.size() + info.wait_binary_semaphores.size() + info.wait_queue_submit_indices.size());
        signals.reserve(info.signal_timeline_semaphores.size() + info.signal_binary_semaphores.size() + 1);

        for (auto const & list : info.command_lists)
        {
            auto const * impl = checked_handle(object, list);
            if (static_cast<QueueType>(impl->info.queue_type) != info.queue.type)
                check_result(DAXA_RESULT_ERROR_CMD_LIST_SUBMIT_QUEUE_TYPE_MISMATCH, "command list recorded for a different queue type");
            validate_resources(*this, *impl->command_arena);
            commands.push_back({
                .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
                .commandBuffer = impl->command_arena->vk_command_buffer,
            });
        }
        for (auto const & [semaphore, value] : info.wait_timeline_semaphores)
            waits.push_back(semaphore_info(checked_handle(object, semaphore)->vk_semaphore, value));
        for (auto const & semaphore : info.wait_binary_semaphores)
            waits.push_back(semaphore_info(checked_handle(object, semaphore)->vk_semaphore));
        for (auto const & [source, index] : info.wait_queue_submit_indices)
            waits.push_back(semaphore_info(object->get_queue(source).gpu_queue_local_timeline, index));
        for (auto const & [semaphore, value] : info.signal_timeline_semaphores)
            signals.push_back(semaphore_info(checked_handle(object, semaphore)->vk_semaphore, value));
        for (auto const & semaphore : info.signal_binary_semaphores)
            signals.push_back(semaphore_info(checked_handle(object, semaphore)->vk_semaphore));

        // Reserve and signal indices under the same lock so concurrent submitters cannot reorder them.
        std::unique_lock queue_lock{queue.mtx};
        u64 const index = object->global_submit_timeline.fetch_add(1) + 1;
        queue.latest_pending_submit_timeline_value.store(index);
        signals.push_back(semaphore_info(queue.gpu_queue_local_timeline, index));
        for (auto const & list : info.command_lists)
            retire_resources(*this, *list.get()->command_arena);

        VkSubmitInfo2 const submit{
            .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
            .waitSemaphoreInfoCount = static_cast<u32>(waits.size()),
            .pWaitSemaphoreInfos = waits.data(),
            .commandBufferInfoCount = static_cast<u32>(commands.size()),
            .pCommandBufferInfos = commands.data(),
            .signalSemaphoreInfoCount = static_cast<u32>(signals.size()),
            .pSignalSemaphoreInfos = signals.data(),
        };
        check_result(static_cast<daxa_Result>(vkQueueSubmit2(queue.vk_queue, 1, &submit, VK_NULL_HANDLE)), "failed to submit commands");
        return index;
    }

    void Device::present_frame(PresentInfo const & info)
    {
        auto * swapchain = checked_handle(object, info.swapchain);
        if (info.queue.type != swapchain->info.queue_type)
            check_result(DAXA_RESULT_ERROR_PRESENT_QUEUE_TYPE_MISMATCH, "swapchain was created for a different queue type");
        auto & queue = object->get_queue(info.queue);
        std::vector<VkSemaphore> waits;
        waits.reserve(info.wait_binary_semaphores.size());
        for (auto const & semaphore : info.wait_binary_semaphores)
            waits.push_back(checked_handle(object, semaphore)->vk_semaphore);

        std::unique_lock lock{queue.mtx};
        bool const use_id = (object->properties.implicit_features & ImplicitFeatureFlagBits::PRESENT_WAIT) != ImplicitFeatureFlagBits::NONE;
        u64 const id = swapchain->present_id_counter + 1;
        VkPresentIdKHR const present_id{
            .sType = VK_STRUCTURE_TYPE_PRESENT_ID_KHR,
            .swapchainCount = 1,
            .pPresentIds = &id,
        };
        VkPresentInfoKHR const present{
            .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
            .pNext = use_id ? &present_id : nullptr,
            .waitSemaphoreCount = static_cast<u32>(waits.size()),
            .pWaitSemaphores = waits.data(),
            .swapchainCount = 1,
            .pSwapchains = &swapchain->vk_swapchain,
            .pImageIndices = &swapchain->current_image_index,
        };
        auto const result = static_cast<daxa_Result>(vkQueuePresentKHR(queue.vk_queue, &present));
        if (use_id)
        {
            // Never reuse an ID, but only allow waits for frames that reached the presentation engine.
            swapchain->present_id_counter = id;
            if (result == DAXA_RESULT_SUCCESS || result == DAXA_RESULT_SUBOPTIMAL_KHR)
                swapchain->valid_present_id = id;
        }
        check_result(result, "failed to present frame", {DAXA_RESULT_SUCCESS, DAXA_RESULT_SUBOPTIMAL_KHR, DAXA_RESULT_ERROR_OUT_OF_DATE_KHR});
    }
} // namespace hatsune
