#include <hatsune/hatsune.hpp>

#include <algorithm>
#include <array>
#include <iostream>
#include <X11/Xlib.h>

namespace hs = hatsune;

static auto present(Display * display, Window window) -> int
{
    auto instance = hs::create_instance({.app_name = "X11 presentation"});
    auto const selected = instance.try_choose_device({}, {});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    auto const native = hs::NativeWindowInfoXlib{.display = display, .window = window};
    auto const surface = device.query_surface(native);
    if (!surface)
    {
        std::cout << "No presentation support for this X11 display and device\n";
        return 77;
    }
    if ((surface->supported_usage & hs::ImageUsageFlagBits::TRANSFER_DST) == hs::ImageUsageFlagBits::NONE)
        return 77;
    auto const format = surface->choose_format();
    if (!format || !std::ranges::contains(surface->present_modes, hs::PresentMode::FIFO))
        return 1;
    auto const preferred = surface->choose_format(std::array{hs::SurfaceFormat{.format = format->format}});
    if (!preferred || preferred->format != format->format || preferred->color_space != format->color_space)
        return 1;

    auto swapchain = device.create_swapchain({
        .native_window_info = native,
        .surface_format = *format,
        .image_usage = hs::ImageUsageFlagBits::TRANSFER_DST,
        .name = "X11 swapchain",
    });
    auto const present_wait = (device.properties().implicit_features & hs::ImplicitFeatureFlagBits::PRESENT_WAIT) != hs::ImplicitFeatureFlagBits::NONE;
    auto window_extent = [&]() -> hs::Extent2D
    {
        XWindowAttributes attributes{};
        if (!XGetWindowAttributes(display, window, &attributes))
            return {};
        return {static_cast<hs::u32>(attributes.width), static_cast<hs::u32>(attributes.height)};
    };
    auto const initial_extent = swapchain.get_surface_extent();
    hs::u64 previous_id = 0;
    for (hs::u64 frame = 1; frame <= 6; ++frame)
    {
        if (frame == 4)
        {
            XResizeWindow(display, window, 144, 112);
            auto const requested = window_extent();
            swapchain.resize();
            // Fractional scaling on Xwayland can generate a second configure event.
            if (requested != window_extent())
                swapchain.resize();
        }
        auto const expected = window_extent();
        auto const extent = swapchain.get_surface_extent();
        if (extent != expected || (frame >= 4 && expected == initial_extent) || swapchain.info().present_mode != hs::PresentMode::FIFO)
        {
            std::cerr << "Frame " << frame << ": surface " << extent.x << 'x' << extent.y << ", X11 " << expected.x << 'x' << expected.y
                      << ", initial " << initial_extent.x << 'x' << initial_extent.y << ", mode " << static_cast<int>(swapchain.info().present_mode) << '\n';
            return 1;
        }
        auto const image = swapchain.acquire_next_image();
        if (image.is_empty() || swapchain.current_cpu_timeline_value() != frame)
        {
            std::cerr << "Frame " << frame << ": acquire failed or wrong timeline " << swapchain.current_cpu_timeline_value() << '\n';
            return 1;
        }
        auto recorder = device.create_command_recorder({});
        recorder.pipeline_image_barrier({.dst_access = hs::AccessConsts::CLEAR_WRITE, .image = image, .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
        recorder.clear_image({.image = image, .clear_value = std::array{0.1f, 0.2f, 0.3f, 1.0f}});
        recorder.pipeline_image_barrier({.src_access = hs::AccessConsts::CLEAR_WRITE, .image = image, .layout_operation = hs::ImageLayoutOperation::TO_PRESENT_SRC});
        device.submit_commands({
            .command_lists = std::array{recorder.complete_current_commands()},
            .wait_binary_semaphores = std::array{swapchain.current_acquire_semaphore()},
            .signal_binary_semaphores = std::array{swapchain.current_present_semaphore()},
            .signal_timeline_semaphores = std::array{swapchain.current_timeline_pair()},
        });
        device.present_frame({.wait_binary_semaphores = std::array{swapchain.current_present_semaphore()}, .swapchain = swapchain});
        auto const id = swapchain.current_present_id();
        if (present_wait ? id <= previous_id : id != 0)
        {
            std::cerr << "Frame " << frame << ": present ID " << id << " after " << previous_id << '\n';
            return 1;
        }
        previous_id = id;
        device.collect_garbage();
    }
    device.wait_idle();
    std::cout << device.properties().device_name << ": presented 6 frames with resize, last ID " << previous_id << '\n';
    return swapchain.gpu_timeline_semaphore().value() == 6 ? 0 : 1;
}

auto main() -> int
{
    XInitThreads();
    auto * display = XOpenDisplay(nullptr);
    if (!display)
        return 77;
    // Avoid taking focus or showing a window on a developer's desktop.
    auto window = XCreateSimpleWindow(display, DefaultRootWindow(display), -512, -512, 128, 96, 0, 0, 0);
    XSetWindowAttributes attributes{.override_redirect = True};
    XChangeWindowAttributes(display, window, CWOverrideRedirect, &attributes);
    XMapWindow(display, window);
    XSync(display, False);
    auto const result = present(display, window);
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return result;
}
