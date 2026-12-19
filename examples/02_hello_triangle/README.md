# 02 · Hello Triangle

让三角形出现在真实的 GLFW 窗口中。[main.cpp](main.cpp) 直接调用 GLFW 和 Hatsune，不经过示例框架、TaskGraph 或统一主循环。

在仓库根目录使用[默认预设](../../docs/build.md)。需要 GLFW 3.4+ 和 Win32、X11、Wayland 后端之一，缺少构建依赖时 CMake 跳过本目标。无窗口环境可以直接读 [03](../03_bindless_scene/README.md)。

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_hello_triangle
./build/hatsune/examples/02_hello_triangle/hatsune_hello_triangle
ctest --preset hatsune -R '^hello_triangle$'
```

窗口中会出现一枚缓慢摆动的彩色三角形。调整窗口大小时三角形保持比例；按 `Esc` 或关闭窗口退出。`--smoke` 呈现六帧后自动退出并检查时间线。

- **平台接入**：用 `GLFW_NO_API` 创建窗口，`native_window()` 只负责把原生句柄交给 Hatsune。窗口必须比交换链活得更久。对应的[构建探测](../Glfw.cmake)不会把 GLFW 链接到 Core。
- **交换链**：先查询表面格式，再按实际格式创建光栅管线。[triangle.slang](triangle.slang) 通过 `SV_VertexID` 生成三个顶点，无需上传网格。
- **每帧**：获取图像、切换布局、开始动态渲染、绘制、切换到呈现布局、提交并呈现。提交等待获取信号量，同时发出呈现信号和交换链时间线信号。
- **调整尺寸**：使用帧缓冲的像素尺寸。零尺寸时等待窗口事件；获取失败时即使尺寸未变也重建交换链。详见[窗口与交换链](../../docs/presentation.md)。

[学习路线](../README.md) · 下一步：[03 · Bindless Scene](../03_bindless_scene/README.md)
