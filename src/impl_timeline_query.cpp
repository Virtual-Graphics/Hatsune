#include "impl_core.hpp"

#include "impl_timeline_query.hpp"

#include <utility>

#include "impl_device.hpp"
#include "impl_instance.hpp"

auto Device::create_timeline_query_pool(TimelineQueryPoolInfo const & info) -> TimelineQueryPool
{
    if (info.query_count == 0)
        check_result(BackendResult::RANGE_OUT_OF_BOUNDS, "timestamp pool must contain at least one query");
    auto impl = std::make_unique<ImplTimelineQueryPool>();
    impl->device = object;
    impl->info = info;
    VkQueryPoolCreateInfo const create{
        .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
        .queryType = VK_QUERY_TYPE_TIMESTAMP,
        .queryCount = info.query_count,
    };
    check_result(static_cast<BackendResult>(vkCreateQueryPool(object->vk_device, &create, nullptr, &impl->vk_timeline_query_pool)), "failed to create timestamp pool");
    vkResetQueryPool(object->vk_device, impl->vk_timeline_query_pool, 0, info.query_count);
    object->name_object(VK_OBJECT_TYPE_QUERY_POOL, std::bit_cast<u64>(impl->vk_timeline_query_pool), info.name);
    object->inc_child_refcnt();
    TimelineQueryPool pool;
    pool.object = impl.release();
    return pool;
}

auto TimelineQueryPool::info() const -> TimelineQueryPoolInfo const & { return object->info; }

auto TimelineQueryPool::get_query_results(u32 start_index, u32 count) const -> std::vector<u64>
{
    if (count == 0)
        return {};
    if (start_index >= info().query_count || count > info().query_count - start_index)
        check_result(BackendResult::RANGE_OUT_OF_BOUNDS, "timestamp query range exceeds pool size");
    std::vector<u64> results(usize{count} * 2);
    auto const result = vkGetQueryPoolResults(object->device->vk_device, object->vk_timeline_query_pool,
                                              start_index, count, results.size() * sizeof(u64), results.data(), 2 * sizeof(u64),
                                              VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    check_result(static_cast<BackendResult>(result), "failed to read timestamps", {BackendResult::SUCCESS, BackendResult::NOT_READY});
    return results;
}

void ImplTimelineQueryPool::zero_ref_callback(ImplHandle const * handle)
{
    auto * self = static_cast<ImplTimelineQueryPool const *>(handle);
    {
        // The lock must be released before dropping the device reference:
        // destroying the device collects garbage, which locks zombies_mtx again.
        std::unique_lock const lock{self->device->zombies_mtx};
        u64 const submit_timeline = self->device->global_submit_timeline.load(std::memory_order::relaxed);
        self->device->timeline_query_pool_zombies.emplace_front(
            submit_timeline,
            TimelineQueryPoolZombie{
                .vk_timeline_query_pool = self->vk_timeline_query_pool,
            });
    }
    self->device->dec_child_refcnt(
        ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

// --- End Internals ---