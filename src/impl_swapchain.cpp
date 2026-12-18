#include "impl_swapchain.hpp"
#include "impl_device.hpp"
#include "impl_instance.hpp"

#include <algorithm>
#include <format>
#include <hatsune/profiling.hpp>

namespace hatsune
{
    namespace
    {
        auto create_surface(VkInstance instance, NativeWindowInfo const & window, VkSurfaceKHR & surface) -> VkResult
        {
#if defined(_WIN32)
            if (auto const * win32 = std::get_if<NativeWindowInfoWin32>(&window); win32 && win32->hwnd)
            {
                VkWin32SurfaceCreateInfoKHR const info{
                    .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
                    .hinstance = GetModuleHandleA(nullptr),
                    .hwnd = static_cast<HWND>(win32->hwnd),
                };
                auto create = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(vkGetInstanceProcAddr(instance, "vkCreateWin32SurfaceKHR"));
                if (create)
                    return create(instance, &info, nullptr, &surface);
            }
#endif
#if HATSUNE_BUILT_WITH_X11
            if (auto const * xlib = std::get_if<NativeWindowInfoXlib>(&window); xlib && xlib->display && xlib->window)
            {
                VkXlibSurfaceCreateInfoKHR const info{
                    .sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR,
                    .dpy = static_cast<Display *>(xlib->display),
                    .window = xlib->window,
                };
                auto create = reinterpret_cast<PFN_vkCreateXlibSurfaceKHR>(vkGetInstanceProcAddr(instance, "vkCreateXlibSurfaceKHR"));
                if (create)
                    return create(instance, &info, nullptr, &surface);
            }
#endif
#if HATSUNE_BUILT_WITH_WAYLAND
            if (auto const * wayland = std::get_if<NativeWindowInfoWayland>(&window); wayland && wayland->display && wayland->surface)
            {
                VkWaylandSurfaceCreateInfoKHR const info{
                    .sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR,
                    .display = static_cast<wl_display *>(wayland->display),
                    .surface = static_cast<wl_surface *>(wayland->surface),
                };
                auto create = reinterpret_cast<PFN_vkCreateWaylandSurfaceKHR>(vkGetInstanceProcAddr(instance, "vkCreateWaylandSurfaceKHR"));
                if (create)
                    return create(instance, &info, nullptr, &surface);
            }
#endif
            return VK_ERROR_EXTENSION_NOT_PRESENT;
        }

        template <typename T>
        auto enumerate_surface(VkPhysicalDevice physical, VkSurfaceKHR surface, auto query) -> std::vector<T>
        {
            std::vector<T> values;
            for (;;)
            {
                u32 count = 0;
                check_result(static_cast<BackendResult>(query(physical, surface, &count, nullptr)), "failed to query surface capabilities");
                if (!count)
                    return {};
                values.resize(count);
                auto const result = query(physical, surface, &count, values.data());
                if (result == VK_INCOMPLETE)
                    continue;
                check_result(static_cast<BackendResult>(result), "failed to enumerate surface capabilities");
                values.resize(count);
                return values;
            }
        }

        auto surface_info(ImplDevice const & device, VkSurfaceKHR surface, QueueType type, VkSurfaceCapabilitiesKHR & caps) -> std::optional<SurfaceInfo>
        {
            auto const index = static_cast<u32>(type);
            if (index >= device.queue_families.size() || !device.queue_families[index].queue_count)
                return std::nullopt;
            auto const physical = device.vk_physical_device;
            auto const family = device.queue_families[index].vk_queue_type_index;
            VkBool32 supported = VK_FALSE;
            auto const status = vkGetPhysicalDeviceSurfaceSupportKHR(physical, family, surface, &supported);
            if (status == VK_ERROR_SURFACE_LOST_KHR)
                return std::nullopt;
            check_result(static_cast<BackendResult>(status), "failed to query presentation support");
            if (!supported)
                return std::nullopt;

            auto const result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps);
            if (result == VK_ERROR_SURFACE_LOST_KHR)
                return std::nullopt;
            check_result(static_cast<BackendResult>(result), "failed to query surface capabilities");
            SurfaceInfo info;
            info.supported_usage = {caps.supportedUsageFlags};
            for (auto const & format : enumerate_surface<VkSurfaceFormatKHR>(physical, surface, vkGetPhysicalDeviceSurfaceFormatsKHR))
                info.formats.push_back({static_cast<Format>(format.format), static_cast<ColorSpace>(format.colorSpace)});
            for (auto mode : enumerate_surface<VkPresentModeKHR>(physical, surface, vkGetPhysicalDeviceSurfacePresentModesKHR))
            {
                // Do not expose modes from extensions that were not enabled.
                if (mode == VK_PRESENT_MODE_IMMEDIATE_KHR || mode == VK_PRESENT_MODE_MAILBOX_KHR ||
                    mode == VK_PRESENT_MODE_FIFO_KHR || mode == VK_PRESENT_MODE_FIFO_RELAXED_KHR)
                    info.present_modes.push_back(static_cast<PresentMode>(mode));
            }
            return info;
        }
    } // namespace

    auto Device::query_surface(NativeWindowInfo const & window, QueueType type) const -> std::optional<SurfaceInfo>
    {
        VkSurfaceKHR surface = {};
        auto const instance = object->instance->vk_instance;
        auto const result = create_surface(instance, window, surface);
        if (result == VK_ERROR_EXTENSION_NOT_PRESENT || result == VK_ERROR_SURFACE_LOST_KHR)
            return std::nullopt;
        check_result(static_cast<BackendResult>(result), "failed to create surface");
        defer { vkDestroySurfaceKHR(instance, surface, nullptr); };
        VkSurfaceCapabilitiesKHR caps{};
        return surface_info(*object, surface, type, caps);
    }

    auto SurfaceInfo::choose_format(std::span<SurfaceFormat const> preferred) const -> std::optional<SurfaceFormat>
    {
        if (preferred.empty() && !formats.empty())
            return formats.front();
        for (auto const & request : preferred)
            for (auto const & available : formats)
                if (request.format == available.format && (request.color_space == ColorSpace::MAX_ENUM || request.color_space == available.color_space))
                    return available;
        return std::nullopt;
    }

    auto Device::create_swapchain(SwapchainInfo const & info) -> Swapchain
    {
        if (info.max_allowed_frames_in_flight == 0)
            check_result(BackendResult::RANGE_OUT_OF_BOUNDS, "a swapchain needs at least one frame in flight");
        Swapchain result;
        result.object = new ImplSwapchain{};
        auto & impl = *result.object;
        impl.device = object;
        object->inc_child_refcnt();
        impl.info = info;
        auto const status = create_surface(object->instance->vk_instance, info.native_window_info, impl.vk_surface);
        check_result(static_cast<BackendResult>(status), "failed to create swapchain surface");
        check_result(impl.recreate(), "failed to create swapchain");
        impl.gpu_frame_timeline = create_timeline_semaphore({.name = std::format("{} frame timeline", info.name.view())});
        return result;
    }

    void Swapchain::resize(Extent2D framebuffer_extent)
    {
        if (auto * window = std::get_if<NativeWindowInfoWayland>(&object->info.native_window_info))
        {
            if (framebuffer_extent.x && framebuffer_extent.y)
            {
                window->width = framebuffer_extent.x;
                window->height = framebuffer_extent.y;
            }
        }
        check_result(object->recreate(), "failed to resize swapchain", {BackendResult::SUCCESS, BackendResult::ERROR_OUT_OF_DATE_KHR});
    }

    void Swapchain::set_present_mode(PresentMode mode)
    {
        object->info.present_mode = mode;
        check_result(object->recreate(), "failed to change present mode");
    }

    void Swapchain::wait_for_next_frame()
    {
        auto const next = current_cpu_timeline_value() + 1;
        auto const limit = object->info.max_allowed_frames_in_flight;
        if (next > limit && !object->gpu_frame_timeline.wait_for_value(next - limit))
            check_result(BackendResult::TIMEOUT, "failed to wait for next frame");
    }

    auto Swapchain::acquire_next_image() -> ImageId
    {
        if (!object->vk_swapchain)
            return {};
        wait_for_next_frame();
        auto const acquire_index = (current_cpu_timeline_value() + 1) % object->acquire_semaphores.size();
        auto const result = vkAcquireNextImageKHR(object->device->vk_device, object->vk_swapchain, UINT64_MAX,
            object->acquire_semaphores[acquire_index].get()->vk_semaphore, VK_NULL_HANDLE, &object->current_image_index);
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_ERROR_SURFACE_LOST_KHR || result == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT)
            return {};
        // SUBOPTIMAL still acquires an image and signals its semaphore.
        check_result(static_cast<BackendResult>(result), "failed to acquire image", {BackendResult::SUCCESS, BackendResult::SUBOPTIMAL_KHR});
        object->acquire_semaphore_index = acquire_index;
        ++object->cpu_frame_timeline;
        return object->images[object->current_image_index];
    }

    auto Swapchain::current_acquire_semaphore() const -> BinarySemaphore const & { return object->acquire_semaphores[object->acquire_semaphore_index]; }
    auto Swapchain::current_present_semaphore() const -> BinarySemaphore const & { return object->present_semaphores[object->current_image_index]; }
    auto Swapchain::current_cpu_timeline_value() const -> u64 { return object->cpu_frame_timeline; }
    auto Swapchain::gpu_timeline_semaphore() const -> TimelineSemaphore const & { return object->gpu_frame_timeline; }
    auto Swapchain::current_timeline_pair() const -> std::pair<TimelineSemaphore, u64> { return {gpu_timeline_semaphore(), current_cpu_timeline_value()}; }
    auto Swapchain::current_present_id() const -> u64 { return object->valid_present_id; }
    auto Swapchain::info() const -> SwapchainInfo const & { return object->info; }
    auto Swapchain::get_surface_extent() const -> Extent2D { return {object->surface_extent.width, object->surface_extent.height}; }
    auto Swapchain::get_format() const -> Format { return object->info.surface_format.format; }
    auto Swapchain::get_color_space() const -> ColorSpace { return object->info.surface_format.color_space; }

    auto Swapchain::wait_for_present(u64 id, u64 timeout) const -> bool
    {
        auto * device = object->device;
        if (!device->vkWaitForPresentKHR)
            return false;
        auto const result = device->vkWaitForPresentKHR(device->vk_device, object->vk_swapchain, id, timeout);
        if (result == VK_TIMEOUT || result == VK_SUBOPTIMAL_KHR || result == VK_ERROR_OUT_OF_DATE_KHR ||
            result == VK_ERROR_SURFACE_LOST_KHR || result == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT)
            return false;
        check_result(static_cast<BackendResult>(result), "failed to wait for present");
        return true;
    }
} // namespace hatsune

auto ImplSwapchain::recreate() -> BackendResult
{
    HATSUNE_PROFILE_SCOPE(__FUNCTION__);
    BackendResult result = BackendResult::SUCCESS;

    // Drain outstanding presents before reading the new window extent. The compositor
    // can still apply resize events while we wait for the old swapchain to become idle.
    if (vk_swapchain)
    {
        result = device->wait_idle();
        if (result != BackendResult::SUCCESS)
            return result;
    }
    VkSurfaceCapabilitiesKHR surface_capabilities{};
    auto const surface = surface_info(*device, vk_surface, info.queue_type, surface_capabilities);
    if (!surface)
        return BackendResult::ERROR_QUEUE_DOES_NOT_SUPPORT_SURFACE;
    if (!std::ranges::contains(surface->present_modes, info.present_mode))
        return BackendResult::DEVICE_SURFACE_UNSUPPORTED_PRESENT_MODE;
    auto const format = surface->choose_format(std::span{&info.surface_format, 1});
    if (!format)
        return BackendResult::NO_SUITABLE_FORMAT_FOUND;
    info.surface_format = *format;

    ImageUsageFlags const usage = info.image_usage | ImageUsageFlagBits::COLOR_ATTACHMENT;
    if ((surface->supported_usage & usage) != usage)
        return BackendResult::ERROR_IMAGE_USAGE_NOT_SUPPORTED_KHR;

    surface_extent.width = surface_capabilities.currentExtent.width;
    surface_extent.height = surface_capabilities.currentExtent.height;
#if defined(__linux__) && HATSUNE_BUILT_WITH_WAYLAND
    if (NativeWindowInfoWayland * wayland_info = std::get_if<NativeWindowInfoWayland>(&info.native_window_info))
    {
        // Quoting Vulkan spec:
        // > "On Wayland, currentExtent is the special value (0xFFFFFFFF, 0xFFFFFFFF),
        //    indicating that the surface size will be determined by the extent of a swapchain targeting the surface.
        //    Whatever the application sets a swapchain’s imageExtent to will be the size of the window, after the first image is presented."
        // Therefore, if the wayland compositor has no preference for the window size, we use the size provided by the user
        if (surface_capabilities.currentExtent.width == UINT32_MAX || surface_capabilities.currentExtent.height == UINT32_MAX)
        {
            // For Wayland, we must use the stored window dimensions
            surface_extent.width = std::clamp(
                wayland_info->width,
                surface_capabilities.minImageExtent.width,
                surface_capabilities.maxImageExtent.width);
            surface_extent.height = std::clamp(
                wayland_info->height,
                surface_capabilities.minImageExtent.height,
                surface_capabilities.maxImageExtent.height);
        }
    }
#endif // #if defined(__linux__) && HATSUNE_BUILT_WITH_WAYLAND

    // WORKAROUND
    // Some AMD RDNA4 drivers can not handle passing the old swapchain to swapchain resizing.
    // We must destroy the old swapchain and then create the new one fresh.
    if (this->vk_swapchain)
    {
        vkDestroySwapchainKHR(this->device->vk_device, this->vk_swapchain, nullptr);
        this->vk_swapchain = VK_NULL_HANDLE;
    }

    this->partial_cleanup();

    VkSwapchainCreateInfoKHR const swapchain_create_info{
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .pNext = nullptr,
        .flags = 0,
        .surface = this->vk_surface,
        .minImageCount = surface_capabilities.maxImageCount == 0
                             ? std::max(3u, surface_capabilities.minImageCount)
                             : std::clamp(3u, surface_capabilities.minImageCount, surface_capabilities.maxImageCount),
        .imageFormat = static_cast<VkFormat>(info.surface_format.format),
        .imageColorSpace = static_cast<VkColorSpaceKHR>(info.surface_format.color_space),
        .imageExtent = surface_extent,
        .imageArrayLayers = 1,
        .imageUsage = usage.data,
        .imageSharingMode = VkSharingMode::VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = static_cast<VkSurfaceTransformFlagBitsKHR>(info.present_operation),
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        .presentMode = static_cast<VkPresentModeKHR>(info.present_mode),
        .clipped = VK_TRUE,
        .oldSwapchain = VK_NULL_HANDLE,
    };

    {
        HATSUNE_PROFILE_SCOPE("vkCreateSwapchainKHR");
        result = static_cast<BackendResult>(vkCreateSwapchainKHR(
            this->device->vk_device,
            &swapchain_create_info,
            nullptr,
            &this->vk_swapchain));
    }
    if (result != BackendResult::SUCCESS)
        return result;

    defer
    {
        if (result != BackendResult::SUCCESS)
        {
            if (this->vk_swapchain)
            {
                vkDestroySwapchainKHR(this->device->vk_device, this->vk_swapchain, nullptr);
                this->vk_swapchain = VK_NULL_HANDLE;
            }
            for (auto & image : this->images)
            {
                if (!image.is_empty())
                {
                    [[maybe_unused]] auto _ignore = device->release(image);
                }
            }
            this->images.clear();
        }
    };

    u32 image_count = 0;
    std::vector<VkImage> swapchain_images = {};
    result = static_cast<BackendResult>(vkGetSwapchainImagesKHR(this->device->vk_device, vk_swapchain, &image_count, nullptr));
    if (result != BackendResult::SUCCESS)
        return result;

    swapchain_images.resize(image_count);
    result = static_cast<BackendResult>(vkGetSwapchainImagesKHR(this->device->vk_device, vk_swapchain, &image_count, swapchain_images.data()));
    if (result != BackendResult::SUCCESS)
        return result;

    this->images.resize(image_count);
    current_image_index = 0;
    acquire_semaphore_index = 0;
    for (u32 i = 0; i < images.size(); i++)
    {
        ImageInfo const image_info = {
            .format = info.surface_format.format,
            .size = {this->surface_extent.width, this->surface_extent.height, 1},
            .usage = usage,
            .name = this->info.name.c_str(),
        };
        ImageId id = {};
        result = this->device->new_swapchain_image(swapchain_images[i], static_cast<VkFormat>(info.surface_format.format), i, usage, image_info, &id);
        if (result != BackendResult::SUCCESS)
            return result;

        this->images[i] = id;
    }

    // Semaphores are recreated with the swapchain: after a failed present they may still be pending,
    // and there must be one present semaphore per (possibly changed number of) swapchain image.
    this->acquire_semaphores.clear();
    this->present_semaphores.clear();
    for (usize i = 0; i < info.max_allowed_frames_in_flight; ++i)
        acquire_semaphores.push_back(ImplBinarySemaphore::create(device, {.name = std::format("{} acquire {}", info.name.view(), i)}));
    for (usize i = 0; i < images.size(); ++i)
        present_semaphores.push_back(ImplBinarySemaphore::create(device, {.name = std::format("{} present {}", info.name.view(), i)}));

    if ((this->device->instance->info.flags & InstanceFlagBits::DEBUG_UTILS) != InstanceFlagBits::NONE && !this->info.name.empty())
    {
        VkDebugUtilsObjectNameInfoEXT const swapchain_name_info{
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
            .pNext = nullptr,
            .objectType = VK_OBJECT_TYPE_SWAPCHAIN_KHR,
            .objectHandle = std::bit_cast<u64>(this->vk_swapchain),
            .pObjectName = this->info.name.c_str(),
        };
        this->device->vkSetDebugUtilsObjectNameEXT(this->device->vk_device, &swapchain_name_info);
    }

    return BackendResult::SUCCESS;
}

void ImplSwapchain::partial_cleanup()
{
    for (auto & image : this->images)
    {
        // TODO:    Add special function that only swapchains can call do destroy these images.
        //          Make it fully illegal to destroy swapchain images from user side!
        [[maybe_unused]] auto _ignore = device->release(image);
    }
    this->images.clear();
}

void ImplSwapchain::full_cleanup()
{
    this->partial_cleanup();
    if (this->vk_swapchain != VK_NULL_HANDLE)
    {
        // Due to wsi limitations we need to wait idle before destroying the swapchain.
        [[maybe_unused]] auto const result = device->wait_idle();
        vkDestroySwapchainKHR(this->device->vk_device, this->vk_swapchain, nullptr);
    }
    if (this->vk_surface != VK_NULL_HANDLE)
    {
        vkDestroySurfaceKHR(this->device->instance->vk_instance, this->vk_surface, nullptr);
    }
    if (this->device != nullptr)
    {
        this->device->dec_child_refcnt(
            ImplDevice::zero_ref_callback,
            this->device->instance);
    }
}

void ImplSwapchain::zero_ref_callback(ImplHandle const * handle)
{
    auto * self = static_cast<ImplSwapchain *>(const_cast<ImplHandle *>(handle));
    if (self->device != nullptr)
    {
        self->full_cleanup();
    }
    delete self;
}

// --- End Internals ---
