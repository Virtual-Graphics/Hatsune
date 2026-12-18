#include "impl_core.hpp"

#include "impl_sync.hpp"
#include "impl_device.hpp"
#include "impl_instance.hpp"

namespace hatsune
{
    namespace
    {
        template <typename Impl, typename Info>
        auto create_semaphore(ImplDevice * device, Info const & info) -> Impl *
        {
            auto impl = std::make_unique<Impl>();
            impl->device = device;
            impl->info = info;
            VkSemaphoreTypeCreateInfo type{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
            if constexpr (std::same_as<Impl, ImplTimelineSemaphore>)
            {
                type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
                type.initialValue = info.initial_value;
            }
            VkSemaphoreCreateInfo const create{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, .pNext = &type};
            check_result(static_cast<BackendResult>(vkCreateSemaphore(device->vk_device, &create, nullptr, &impl->vk_semaphore)), "failed to create semaphore");
            device->name_object(VK_OBJECT_TYPE_SEMAPHORE, std::bit_cast<u64>(impl->vk_semaphore), info.name);
            device->inc_child_refcnt();
            return impl.release();
        }
    } // namespace

    auto ImplBinarySemaphore::create(ImplDevice * device, BinarySemaphoreInfo const & info) -> BinarySemaphore
    {
        BinarySemaphore semaphore;
        semaphore.object = create_semaphore<ImplBinarySemaphore>(device, info);
        return semaphore;
    }

    auto Device::create_binary_semaphore(BinarySemaphoreInfo const & info) -> BinarySemaphore
    {
        return ImplBinarySemaphore::create(object, info);
    }

    auto Device::create_timeline_semaphore(TimelineSemaphoreInfo const & info) -> TimelineSemaphore
    {
        TimelineSemaphore semaphore;
        semaphore.object = create_semaphore<ImplTimelineSemaphore>(object, info);
        return semaphore;
    }

    auto BinarySemaphore::info() const -> BinarySemaphoreInfo const & { return object->info; }
    auto TimelineSemaphore::info() const -> TimelineSemaphoreInfo const & { return object->info; }

    auto TimelineSemaphore::value() const -> u64
    {
        u64 current = {};
        check_result(static_cast<BackendResult>(vkGetSemaphoreCounterValue(object->device->vk_device, object->vk_semaphore, &current)), "failed to query timeline");
        return current;
    }

    void TimelineSemaphore::signal_value(u64 value)
    {
        VkSemaphoreSignalInfo const signal{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO,
            .semaphore = object->vk_semaphore,
            .value = value,
        };
        check_result(static_cast<BackendResult>(vkSignalSemaphore(object->device->vk_device, &signal)), "failed to signal timeline");
    }

    auto TimelineSemaphore::wait_for_value(u64 value, u64 timeout_nanos) -> bool
    {
        VkSemaphoreWaitInfo const wait{
            .sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO,
            .semaphoreCount = 1,
            .pSemaphores = &object->vk_semaphore,
            .pValues = &value,
        };
        auto const result = static_cast<BackendResult>(vkWaitSemaphores(object->device->vk_device, &wait, timeout_nanos));
        check_result(result, "failed to wait for timeline", {BackendResult::SUCCESS, BackendResult::TIMEOUT});
        return result == BackendResult::SUCCESS;
    }

    auto Device::create_event(EventInfo const & info) -> Event
    {
        auto impl = std::make_unique<ImplEvent>();
        impl->device = object;
        impl->info = info;
        VkEventCreateInfo const create{
            .sType = VK_STRUCTURE_TYPE_EVENT_CREATE_INFO,
            .flags = VK_EVENT_CREATE_DEVICE_ONLY_BIT,
        };
        check_result(static_cast<BackendResult>(vkCreateEvent(object->vk_device, &create, nullptr, &impl->vk_event)), "failed to create event");
        object->name_object(VK_OBJECT_TYPE_EVENT, std::bit_cast<u64>(impl->vk_event), info.name);
        object->inc_child_refcnt();
        Event event;
        event.object = impl.release();
        return event;
    }

    auto Event::info() const -> EventInfo const & { return object->info; }
} // namespace hatsune

void ImplBinarySemaphore::zero_ref_callback(ImplHandle const * handle)
{
    auto * self = static_cast<ImplBinarySemaphore const *>(handle);
    {
        // The lock must be released before dropping the device reference:
        // destroying the device collects garbage, which locks zombies_mtx again.
        std::unique_lock const lock{self->device->zombies_mtx};
        u64 const main_queue_cpu_timeline = self->device->global_submit_timeline.load(std::memory_order::relaxed);
        self->device->semaphore_zombies.emplace_front(
            main_queue_cpu_timeline,
            SemaphoreZombie{
                .vk_semaphore = self->vk_semaphore,
            });
    }
    self->device->dec_child_refcnt(
        ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

void ImplTimelineSemaphore::zero_ref_callback(ImplHandle const * handle)
{
    auto * self = static_cast<ImplTimelineSemaphore const *>(handle);
    {
        // The lock must be released before dropping the device reference:
        // destroying the device collects garbage, which locks zombies_mtx again.
        std::unique_lock const lock{self->device->zombies_mtx};
        u64 const main_queue_cpu_timeline = self->device->global_submit_timeline.load(std::memory_order::relaxed);
        self->device->semaphore_zombies.emplace_front(
            main_queue_cpu_timeline,
            SemaphoreZombie{
                .vk_semaphore = self->vk_semaphore,
            });
    }
    self->device->dec_child_refcnt(
        ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

void ImplEvent::zero_ref_callback(ImplHandle const * handle)
{
    auto * self = static_cast<ImplEvent const *>(handle);
    {
        // The lock must be released before dropping the device reference:
        // destroying the device collects garbage, which locks zombies_mtx again.
        std::unique_lock const lock{self->device->zombies_mtx};
        u64 const main_queue_cpu_timeline = self->device->global_submit_timeline.load(std::memory_order::relaxed);
        self->device->split_barrier_zombies.emplace_front(
            main_queue_cpu_timeline,
            EventZombie{
                .vk_event = self->vk_event,
            });
    }
    self->device->dec_child_refcnt(
        ImplDevice::zero_ref_callback,
        self->device->instance);
    delete self;
}

// --- End Internals ---