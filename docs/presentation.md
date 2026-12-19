# 窗口与交换链

[Orrery 的窗口循环](../examples/07_realtime_renderer/window.cpp)展示了如何获取、更新和呈现交换链图像。窗口、输入和帧槽由应用管理；[TaskGraph](task-graph.md) 负责图内的获取等待和呈现信号。如需从零接入 GLFW，可从 [02 · Hello Triangle](../examples/02_hello_triangle/main.cpp) 开始：直接用 `Device` 提交和呈现，不经过图。

## 查询窗口呈现能力

`Device::query_surface()` 先检查当前设备的队列能否向窗口呈现，再返回支持的图像用途、格式与色彩空间组合和呈现模式。不支持时返回 `std::nullopt`。Xlib 使用应用已有的 `Display*` 和 `Window`，它们都必须活到交换链销毁之后。Linux 下不再强制覆盖应用选择的呈现模式。

```cpp
auto window = hatsune::NativeWindowInfoXlib{.display = display, .window = xid};
if (auto surface = device.query_surface(window))
{
    if (auto format = surface->choose_format())
    {
        auto swapchain = device.create_swapchain({
            .native_window_info = window,
            .surface_format = *format,
            .present_mode = hatsune::PresentMode::FIFO,
        });
        // 获取图像、提交命令、呈现。完整循环见下方测试。
    }
}
```

`choose_format()` 默认选择第一个可用组合，也可以传入按优先级排列的 `std::span<SurfaceFormat const>`。没有匹配项时返回 `std::nullopt`。Wayland 下，窗口尺寸或缩放比例变化后，调用 `swapchain.resize({width, height})` 并传入帧缓冲的**像素尺寸**，不要传逻辑窗口尺寸。X11 和 Win32 使用窗口系统报告的尺寸，调用 `swapchain.resize()` 即可。

[X11](../tests/swapchain_x11)、[原生 Wayland](../tests/swapchain_wayland) 和 [Win32](../tests/swapchain_win32) 共用[六帧呈现测试](../tests/swapchain_present.hpp)，第 4 帧调整窗口大小。Wayland 测试需要 `wayland-client` 和带 Wayland 支持的 GLFW 3.4+，不会回退到 XWayland。只有 02、07 的窗口模式和 Wayland 测试使用 GLFW，核心库不依赖它。Linux 两条路径已实测，Win32 尚待 Windows 环境编译和实测。
