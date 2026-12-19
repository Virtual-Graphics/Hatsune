#include "renderer.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <iostream>
#include <memory>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define GLFW_EXPOSE_NATIVE_WIN32
#endif
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

namespace
{
    auto pixels(GLFWwindow * window) -> hs::Extent2D
    {
        int w = 0, h = 0;
        glfwGetFramebufferSize(window, &w, &h);
        return {static_cast<hs::u32>(w), static_cast<hs::u32>(h)};
    }

    auto native_window(GLFWwindow * window, [[maybe_unused]] hs::Extent2D size) -> hs::NativeWindowInfo
    {
#ifdef GLFW_EXPOSE_NATIVE_WIN32
        return hs::NativeWindowInfoWin32{.hwnd = glfwGetWin32Window(window)};
#endif
#ifdef GLFW_EXPOSE_NATIVE_WAYLAND
        if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND)
        {
            return hs::NativeWindowInfoWayland{.display = glfwGetWaylandDisplay(), .surface = glfwGetWaylandWindow(window), .width = size.x, .height = size.y};
        }
#endif
#ifdef GLFW_EXPOSE_NATIVE_X11
        if (glfwGetPlatform() == GLFW_PLATFORM_X11)
            return hs::NativeWindowInfoXlib{.display = glfwGetX11Display(), .window = glfwGetX11Window(window)};
#endif
        throw std::runtime_error("Unsupported GLFW backend");
    }

    struct Controls
    {
        View view;
        double x = 0, y = 0;
        bool dragging = false, paused = false;

        void update(GLFWwindow * window, float dt)
        {
            auto down = [window](int key)
            { return glfwGetKey(window, key) == GLFW_PRESS; };
            if (!paused)
                view.seconds += dt;
            view.yaw += (down(GLFW_KEY_D) - down(GLFW_KEY_A)) * dt;
            view.pitch += (down(GLFW_KEY_W) - down(GLFW_KEY_S)) * dt;
            double mx = 0, my = 0;
            glfwGetCursorPos(window, &mx, &my);
            bool const held = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
            if (held && dragging)
            {
                view.yaw -= float(mx - x) * 0.006f;
                view.pitch += float(my - y) * 0.006f;
            }
            dragging = held;
            x = mx;
            y = my;
            view.pitch = std::clamp(view.pitch, -0.55f, 1.2f);
            view.distance = std::clamp(view.distance, 3.2f, 13.0f);
            view.exposure *= std::exp((down(GLFW_KEY_E) - down(GLFW_KEY_Q)) * dt);
            view.exposure = std::clamp(view.exposure, 0.12f, 5.0f);
        }
    };

    auto controls(GLFWwindow * window) -> Controls &
    {
        return *static_cast<Controls *>(glfwGetWindowUserPointer(window));
    }

    void on_key(GLFWwindow * window, int key, int, int action, int)
    {
        if (action != GLFW_PRESS)
            return;
        auto & input = controls(window);
        if (key == GLFW_KEY_ESCAPE)
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        if (key == GLFW_KEY_SPACE)
            input.paused = !input.paused;
        if (key == GLFW_KEY_R)
            input.view = {};
    }

    void on_scroll(GLFWwindow * window, double, double offset)
    {
        controls(window).view.distance *= std::exp(-0.09f * float(offset));
    }

    void on_error(int, char const * text)
    {
        std::cerr << "GLFW: " << text << '\n';
    }
} // namespace

auto run_window(hs::Device & device, bool smoke) -> int
{
    glfwSetErrorCallback(on_error);
#if defined(GLFW_EXPOSE_NATIVE_X11) && !defined(GLFW_EXPOSE_NATIVE_WAYLAND)
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#elif defined(GLFW_EXPOSE_NATIVE_WAYLAND) && !defined(GLFW_EXPOSE_NATIVE_X11)
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
#endif
    if (!glfwInit())
        return 77;
    struct Terminate
    {
        ~Terminate() { glfwTerminate(); }
    } terminate;
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    if (smoke)
    {
        glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
        glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
        glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    }
    Controls input;
    auto window = glfwCreateWindow(smoke ? 384 : 1280, smoke ? 216 : 720, "Hatsune | Orrery", nullptr, nullptr);
    if (!window)
        return 1;
    glfwSetWindowUserPointer(window, &input);
    glfwSetKeyCallback(window, on_key);
    glfwSetScrollCallback(window, on_scroll);
    glfwPollEvents();
    auto framebuffer = pixels(window);
    while (!framebuffer.x || !framebuffer.y)
    {
        if (glfwWindowShouldClose(window))
            return 0;
        glfwWaitEvents();
        framebuffer = pixels(window);
    }
    auto const native = native_window(window, framebuffer);
    auto const surface = device.query_surface(native);
    if (!surface)
        return 77;
    constexpr auto srgb = hs::ColorSpace::SRGB_NONLINEAR;
    auto const format = surface->choose_format(std::array{
        hs::SurfaceFormat{hs::Format::B8G8R8A8_UNORM, srgb}, hs::SurfaceFormat{hs::Format::R8G8B8A8_UNORM, srgb},
        hs::SurfaceFormat{hs::Format::B8G8R8A8_SRGB, srgb}, hs::SurfaceFormat{hs::Format::R8G8B8A8_SRGB, srgb}});
    if (!format)
        throw std::runtime_error("No 8-bit sRGB display format");

    // These slots belong to this renderer, not to the swapchain image indices.
    constexpr int slot_count = 2;
    auto swapchain = device.create_swapchain({
        .native_window_info = native,
        .surface_format = *format,
        .max_allowed_frames_in_flight = slot_count,
        .name = "Orrery",
    });
    Pipelines pipelines(device, format->format);
    Scene scene(device);
    std::array<std::unique_ptr<Frame>, slot_count> slots;
    auto const initial = swapchain.get_surface_extent();
    hs::u64 presented = 0;
    bool outdated = false;
    double previous = glfwGetTime(), last_title = previous, last_reload = previous;
    hs::u64 last_count = 0;
    std::cout << "Drag or WASD: orbit | Scroll: zoom | Q/E: exposure | Space: pause | R: reset | Esc: exit\n";
    for (;;)
    {
        glfwPollEvents();
        if (glfwWindowShouldClose(window))
            break;
        auto const size = pixels(window);
        if (!size.x || !size.y)
        {
            glfwWaitEvents();
            continue;
        }
        if (outdated || size != framebuffer)
        {
            // Release graph-owned views before invalidating the old swapchain images.
            slots = {};
            swapchain.resize(size);
            framebuffer = size;
            outdated = false;
            device.collect_garbage();
            continue;
        }
        auto & frame = slots[presented % slots.size()];
        // The surface can clamp the requested framebuffer dimensions.
        if (!frame)
            frame = std::make_unique<Frame>(scene, pipelines, swapchain.get_surface_extent(), swapchain);
        auto now = glfwGetTime();
        input.update(window, float(std::min(now - previous, 0.1)));
        previous = now;
        if (now - last_reload >= 0.25)
        {
            last_reload = now;
            auto result = pipelines.manager.reload_all();
            if (auto * error = std::get_if<hs::PipelineReloadError>(&result))
                std::cerr << error->message << '\n';
            else if (std::holds_alternative<hs::PipelineReloadSuccess>(result))
                std::cout << "Reloaded shaders\n";
        }
        auto const image = swapchain.acquire_next_image();
        if (image.is_empty())
        {
            outdated = true;
            continue;
        }
        frame->render(input.view, image);
        ++presented;
        device.collect_garbage();
        if (smoke)
        {
            if (presented == 5)
                glfwSetWindowSize(window, 423, 247);
            if (presented == 12)
                break;
        }
        else if (now - last_title >= 0.5)
        {
            auto title = std::format("Hatsune | Orrery   ·   {:.0f} fps   ·   EV {:+.1f}{}",
                                     (presented - last_count) / (now - last_title), std::log2(input.view.exposure), input.paused ? "   ·   Paused" : "");
            glfwSetWindowTitle(window, title.c_str());
            last_title = now;
            last_count = presented;
        }
    }
    device.wait_idle();
    if (smoke)
    {
        auto const size = swapchain.get_surface_extent();
        std::cout << "Presented " << presented << " frames, " << initial.x << 'x' << initial.y << " -> " << size.x << 'x' << size.y << '\n';
        if (presented != 12 || size == initial || swapchain.gpu_timeline_semaphore().value() != presented)
            return 1;
    }
    return 0;
}
