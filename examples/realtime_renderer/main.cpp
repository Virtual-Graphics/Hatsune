#include "renderer.hpp"

#include <fstream>
#include <iostream>
#include <string_view>

// Use the same draw, sky and post-processing tasks without GLFW or a swapchain.
static void capture(hs::Device & device, char const * path)
{
    constexpr hs::Extent2D size{1280, 720};
    Pipelines pipelines(device);
    Scene scene(device);
    Frame frame(scene, pipelines, size);
    frame.render({});
    auto const pixels = frame.pixels();
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << "P6\n"
        << size.x << ' ' << size.y << "\n255\n";
    for (std::size_t i = 0; i < pixels.size(); i += 4)
        out.write(reinterpret_cast<char const *>(pixels.data() + i), 3);
    out.close();
    std::cout << "Wrote " << path << '\n';
}

auto main(int argc, char ** argv) -> int
try
{
    std::string_view const arg = argc > 1 ? argv[1] : "";
    auto instance = hs::create_instance({.app_name = "Hatsune | Orrery"});
    auto selected = instance.try_choose_device({});
    if (!selected)
    {
        std::cerr << "No compatible Vulkan device\n";
        return 77;
    }
    auto device = instance.create_device(*selected);
    std::cout << "Device: " << device.properties().device_name << std::endl;
    int result = 0;
    if (arg == "--capture" && argc == 3)
        capture(device, argv[2]);
#ifdef HATSUNE_SAMPLE_WINDOW
    else if (argc == 1 || (arg == "--smoke" && argc == 2))
        result = run_window(device, arg == "--smoke");
    else
    {
        std::cerr << "Usage: hatsune_realtime_renderer [--capture output.ppm | --smoke]\n";
        return 1;
    }
#else
    else
    {
        std::cerr << "Built without a supported GLFW backend. Use --capture output.ppm\n";
        return 1;
    }
#endif
    device.collect_garbage();
    return result;
}
catch (std::exception const & error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
