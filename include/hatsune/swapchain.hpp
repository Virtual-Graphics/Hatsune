#pragma once

#include <hatsune/core.hpp>

#include <hatsune/gpu_resources.hpp>
#include <hatsune/sync.hpp>

#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace hatsune
{
    struct SurfaceFormat
    {
        Format format = {};
        ColorSpace color_space = ColorSpace::MAX_ENUM;
    };

    struct NativeWindowInfoWin32
    {
        void * hwnd = {};
    };

    struct NativeWindowInfoXlib
    {
        // Borrowed Xlib Display* and Window. Both must outlive the swapchain.
        void * display = {};
        unsigned long window = {};
    };

    struct NativeWindowInfoWayland
    {
        void* display = {};
        void* surface = {};
        u32 width = {};
        u32 height = {};
    };

    using NativeWindowInfo = std::variant<NativeWindowInfoWin32, NativeWindowInfoXlib, NativeWindowInfoWayland>;

    struct SurfaceInfo
    {
        ImageUsageFlags supported_usage = {};
        std::vector<SurfaceFormat> formats;
        std::vector<PresentMode> present_modes;

        // Preferences are ordered. ColorSpace::MAX_ENUM matches any color space.
        [[nodiscard]] auto choose_format(std::span<SurfaceFormat const> preferred = {}) const -> std::optional<SurfaceFormat>;
    };

    struct SwapchainInfo
    {
        NativeWindowInfo native_window_info = NativeWindowInfoWin32{};
        SurfaceFormat surface_format = {};
        PresentMode present_mode = PresentMode::FIFO;
        PresentOp present_operation = PresentOp::IDENTITY;
        ImageUsageFlags image_usage = {};
        usize max_allowed_frames_in_flight = 2;
        QueueType queue_type = {};
        SmallString name = {};
    };

    /**
     * @brief   Swapchain represents the surface, swapchain and synch primitives regarding acquire and present operations.
     *          The swapchain has a cpu and gpu timeline in order to ensure proper frames in flight.
     *
     * NOTE:
     * * functions that contain 'current' in their name might return different values between calling acquire_next_image
     *
     * THREADSAFETY:
     * * must be externally synchronized
     * * can be passed between different threads
     * * may be accessed by only one thread at the same time
     */
    struct Swapchain final : ManagedPtr<ImplSwapchain>
    {
        friend struct Device;
        Swapchain() = default;

        /// @brief Limits Frames In Flight. Blocks until GPU catches up to the max nr of frames in flight.
        /// WARNING:
        /// * DOES NOT WAIT for the swapchain image to be available, one must STILL use the acquire semaphore!
        /// * This function DOES WAIT until there is a FRAME IN FLIGHT available to prepare on the CPU!
        /// * Function is entirely optional to call, the function acquire_next_image ALSO calls wait_for_next_frame internally.
        void wait_for_next_frame();
        /// @brief The ImageId may change between calls. This must be called to obtain a new swapchain image to be used for rendering.
        /// WARNING:
        /// * ImageIds returned from the swapchain are INVALID after the swapchain is destroyed.
        /// * ImageIds returned from the swapchain are INVALID after calling either resize OR set_present_mode!
        /// @return A swapchain image, that will be ready to render to when the acquire semaphore is signaled. This may return an empty image id if the swapchain is out of date.
        [[nodiscard]] auto acquire_next_image() -> ImageId;
        /// The acquire semaphore must be waited on in the first submission that uses the last acquired image.
        /// Query it again after each successful acquire_next_image call.
        /// @return The binary semaphore that is signaled when the last acquired image is ready to be used.
        [[nodiscard]] auto current_acquire_semaphore() const -> BinarySemaphore const &;
        /// @brief The present semaphore must be signaled in the last submission that uses the last acquired swapchain image.
        /// The present semaphore must be waited on in the present of the last acquired image.
        /// Query it again after each successful acquire_next_image call.
        /// @return The present semaphore that needs to be signaled and waited on for present of the last acquired image.
        [[nodiscard]] auto current_present_semaphore() const -> BinarySemaphore const &;
        /// @brief The last submission that uses the swapchain image needs to signal the timeline with the cpu value.
        /// @return The cpu frame timeline value.
        [[nodiscard]] auto current_cpu_timeline_value() const -> u64;
        /// @brief The swapchain needs to know when the last use of the swapchain happens to limit the frames in flight.
        /// In the last submission that uses the swapchain image, signal this timeline semaphore with the cpu timeline value.
        /// @return the gpu timeline semaphore that needs to be signaled.
        [[nodiscard]] auto gpu_timeline_semaphore() const -> TimelineSemaphore const &;
        /// @brief  The swapchain needs to know when the last use of the swapchain happens to limit the frames in flight.
        ///         In the last submission that uses the swapchain image, signal this timeline semaphore with the cpu timeline value.
        ///         The cpu value timeline is incremented whenever acquire is called.
        ///         The gpu timeline must be manually incremented by the user via a submit.
        ///         The difference between cpu and gpu timeline describes how many frames in flight the gpu is behind the cpu.
        /// @return Returns pair of a gpu timeline and cpu timeline value.
        [[nodiscard]] auto current_timeline_pair() const -> std::pair<TimelineSemaphore, u64>;
        /// @brief  Id of the most recent present on this swapchain that reached the presentation engine.
        ///         Ids keep increasing across swapchain recreation (resize or set_present_mode).
        /// @return The present id, 0 if there was no present yet or ImplicitFeatureFlagBits::PRESENT_WAIT is missing.
        [[nodiscard]] auto current_present_id() const -> u64;
        /// @brief  Blocks until the present with the given id (or a later one) is visible on screen, or the timeout expires.
        ///         Requires ImplicitFeatureFlagBits::PRESENT_WAIT.
        /// THREADSAFETY:
        /// * may be called from another thread than the one presenting, but not while the swapchain is recreated or destroyed.
        /// @return True if the present is visible, false on timeout or if the swapchain is suboptimal or out of date.
        [[nodiscard]] auto wait_for_present(u64 present_id, u64 timeout_nanoseconds) const -> bool;

        /// @brief  When the window size changes the swapchain is in an invalid state for new commands.
        ///         Calling resize will recreate the swapchain with the proper window size.
        /// WARNING:
        /// * Due to wsi limitations this function will WAIT IDLE THE DEVICE.
        /// Pass the new framebuffer size in pixels for Wayland. Fixed-extent
        /// surfaces (Win32, X11) use the size reported by the window system.
        void resize(Extent2D framebuffer_extent = {});
        /// @brief Recreates swapchain with new present mode.
        /// WARNING:
        /// * Due to wsi limitations this function will WAIT IDLE THE DEVICE.
        void set_present_mode(PresentMode present_mode);
        /// THREADSAFETY:
        /// * reference MUST NOT be read after the swapchain is destroyed
        /// * reference is INVALIDATED after calling either resize OR set_present_mode
        /// @return reference to the objects info
        [[nodiscard]] auto info() const -> SwapchainInfo const &;
        [[nodiscard]] auto get_surface_extent() const -> Extent2D;
        [[nodiscard]] auto get_format() const -> Format;
        [[nodiscard]] auto get_color_space() const -> ColorSpace;
    };
} // namespace hatsune
