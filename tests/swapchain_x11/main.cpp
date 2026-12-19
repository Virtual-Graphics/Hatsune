#include "../swapchain_present.hpp"
#include <X11/Xlib.h>

auto main() -> int
{
    XInitThreads();
    auto * display = XOpenDisplay(nullptr);
    if (!display)
        return 77;
    // Some tiling Xwayland compositors resize even override-redirect windows.
    // Present to a child so only this test controls the drawable's extent.
    XSetWindowAttributes attributes{.background_pixel = 0, .override_redirect = True};
    auto parent = XCreateWindow(display, DefaultRootWindow(display), -512, -512, 160, 128, 0,
                                CopyFromParent, InputOutput, CopyFromParent, CWBackPixel | CWOverrideRedirect, &attributes);
    auto window = XCreateSimpleWindow(display, parent, 0, 0, 128, 96, 0, 0, 0);
    XMapWindow(display, parent);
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
                                [&]
                                { XResizeWindow(display, window, 144, 112); });
    XDestroyWindow(display, parent);
    XCloseDisplay(display);
    return result;
}
