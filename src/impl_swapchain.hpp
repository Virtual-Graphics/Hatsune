#pragma once

#include "impl_core.hpp"

#include <hatsune/swapchain.hpp>

// The frame timeline gates acquire semaphore reuse. Presentation may outlive a
// frame submission, so each present semaphore follows an image, not a frame.
struct hatsune::ImplSwapchain final : ImplHandle
{
    ImplDevice * device = {};
    SwapchainInfo info = {};
    VkSwapchainKHR vk_swapchain = {};
    VkSurfaceKHR vk_surface = {};
    VkExtent2D surface_extent = {};

    // Swapchain holds strong references to these objects as it owns them.
    std::vector<ImageId> images = {};
    std::vector<BinarySemaphore> acquire_semaphores = {};
    std::vector<BinarySemaphore> present_semaphores = {};
    // Monotonically increasing frame index.
    u64 cpu_frame_timeline = {};
    // cpu_frame_timeline % frames in flight. used to index the acquire semaphores.
    usize acquire_semaphore_index = {};
    // Gpu timeline semaphore used to track how far behind the gpu is.
    // Used to limit frames in flight.
    TimelineSemaphore gpu_frame_timeline = {};
    // Acquire can return images in arbitrary order.
    u32 current_image_index = {};
    // Id of the most recent present that actually reached the presentation engine, 0 when there was none.
    // Only this one can be waited for, a failed present never completes.
    u64 valid_present_id = {};
    u64 present_id_counter = {};

    void partial_cleanup();
    void full_cleanup();
    auto recreate() -> BackendResult;
    static void zero_ref_callback(ImplHandle const * handle);
};
