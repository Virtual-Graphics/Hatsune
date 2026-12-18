#include "../swapchain_present.hpp"

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WAYLAND
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <cstdlib>

auto main() -> int
{
    if (!std::getenv("WAYLAND_DISPLAY") && !std::getenv("WAYLAND_SOCKET"))
        return 77;
    // Never accept XWayland as a substitute for a native Wayland test.
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
    if (!glfwInit())
        return 77;
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
    glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
    auto * window = glfwCreateWindow(128, 96, "Hatsune Wayland test", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }
    auto extent = [&]() -> hs::Extent2D {
        glfwPollEvents();
        int width = 0, height = 0;
        glfwGetFramebufferSize(window, &width, &height);
        return {static_cast<hs::u32>(width), static_cast<hs::u32>(height)};
    };
    auto const initial = extent();
    auto const native = hs::NativeWindowInfoWayland{
        .display = glfwGetWaylandDisplay(), .surface = glfwGetWaylandWindow(window),
        .width = initial.x, .height = initial.y,
    };
    auto const result = present(native, extent, [&] { glfwSetWindowSize(window, 144, 112); });
    glfwDestroyWindow(window);
    glfwTerminate();
    return result;
}
