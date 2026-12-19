#include <hatsune/hatsune.hpp>
#include <hatsune_shaders/triangle_vs.spv.hpp>
#include <hatsune_shaders/triangle_fs.spv.hpp>

#include <array>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace hs = hatsune;
namespace vs = hs::shaders::triangle_vs;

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
    // Match the scalar layout of Vertex in triangle.slang.
    struct Vertex
    {
        float position[2];
        float color[3];
    };
    static_assert(offsetof(Vertex, color) == 8 && sizeof(Vertex) == 20);

    constexpr Vertex vertices[] = {
        {{0.0f, -1.0f}, {0.12f, 1.0f, 0.85f}},
        {{0.8660254f, 0.5f}, {1.0f, 0.3f, 0.57f}},
        {{-0.8660254f, 0.5f}, {0.32f, 0.4f, 1.0f}},
    };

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
} // namespace

auto main(int argc, char ** argv) -> int
{
    bool smoke = argc == 2 && std::string_view(argv[1]) == "--smoke";
    glfwSetErrorCallback([](int, char const * message)
                         { std::cerr << message << '\n'; });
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
    glfwWindowHint(GLFW_FOCUS_ON_SHOW, smoke ? GLFW_FALSE : GLFW_TRUE);
    auto window = glfwCreateWindow(800, 500, "Hatsune | Hello Triangle", nullptr, nullptr);
    if (!window)
        return 1;
    auto framebuffer = pixels(window);
    while (!framebuffer.x || !framebuffer.y)
    {
        if (glfwWindowShouldClose(window))
            return 0;
        glfwWaitEvents();
        framebuffer = pixels(window);
    }

    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    auto native = native_window(window, framebuffer);
    auto surface = device.query_surface(native);
    if (!surface)
        return 77;
    auto format = surface->choose_format();
    if (!format)
        return 77;
    auto swapchain = device.create_swapchain({.native_window_info = native, .surface_format = *format});
    auto pipeline = device.create_raster_pipeline({
        .vertex_shader_info = vs::shader_info(),
        .fragment_shader_info = hs::shaders::triangle_fs::shader_info(),
        .color_attachments = {{.format = swapchain.get_format()}},
        .push_data_size = vs::push_data_size,
    });

    // Upload once. Each draw passes the address, not a vertex input layout.
    auto vertex_buffer = device.create_buffer({.size = sizeof(vertices), .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE});
    std::memcpy(device.buffer_host_address(vertex_buffer).value(), vertices, sizeof(vertices));
    auto vertex_address = device.device_address(vertex_buffer).value();

    hs::u64 frames = 0;
    while (!glfwWindowShouldClose(window) && glfwGetKey(window, GLFW_KEY_ESCAPE) != GLFW_PRESS)
    {
        glfwPollEvents();
        auto size = pixels(window);
        if (!size.x || !size.y)
        {
            glfwWaitEvents();
            continue;
        }
        if (framebuffer != size)
        {
            swapchain.resize(size);
            framebuffer = size;
        }
        auto image = swapchain.acquire_next_image();
        if (image.is_empty())
        {
            framebuffer = {}; // Recreate even if GLFW reports the same size.
            continue;
        }
        auto extent = swapchain.get_surface_extent();
        auto commands = device.create_command_recorder({});
        commands.pipeline_image_barrier({.dst_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE,
                                         .image = image,
                                         .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
        auto pass = std::move(commands).begin_renderpass({
            .color_attachments = {{.image_view = image.default_view(), .load_op = hs::AttachmentLoadOp::CLEAR, .clear_value = std::array{0.03f, 0.04f, 0.08f, 1.0f}}},
            .render_area = {.width = extent.x, .height = extent.y},
        });
        pass.set_pipeline(pipeline);
        pass.push_data(vs::Params{.vertices = vertex_address, .aspect = float(extent.x) / extent.y, .seconds = float(glfwGetTime())});
        pass.draw({.vertex_count = std::size(vertices)});
        commands = std::move(pass).end_renderpass();
        commands.pipeline_image_barrier({.src_access = hs::AccessConsts::COLOR_ATTACHMENT_OUTPUT_WRITE,
                                         .image = image,
                                         .layout_operation = hs::ImageLayoutOperation::TO_PRESENT_SRC});
        device.submit_commands({
            .command_lists = std::array{commands.complete_current_commands()},
            .wait_binary_semaphores = std::array{swapchain.current_acquire_semaphore()},
            .signal_binary_semaphores = std::array{swapchain.current_present_semaphore()},
            .signal_timeline_semaphores = std::array{swapchain.current_timeline_pair()},
        });
        device.present_frame({.wait_binary_semaphores = std::array{swapchain.current_present_semaphore()}, .swapchain = swapchain});
        device.collect_garbage();
        ++frames;
        if (smoke && frames == 6)
            break;
    }
    device.wait_idle();
    device.destroy_buffer(vertex_buffer);
    device.collect_garbage();
    return smoke && (frames != 6 || swapchain.gpu_timeline_semaphore().value() != frames) ? 1 : 0;
}
