#include "../swapchain_present.hpp"
#include <X11/Xlib.h>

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
    auto window_extent = [&]() -> hs::Extent2D
    {
        XWindowAttributes attributes{};
        if (!XGetWindowAttributes(display, window, &attributes))
            return {};
        return {static_cast<hs::u32>(attributes.width), static_cast<hs::u32>(attributes.height)};
    };
    auto const result = present(hs::NativeWindowInfoXlib{.display = display, .window = window}, window_extent,
                                [&] { XResizeWindow(display, window, 144, 112); });
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return result;
}
