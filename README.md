# Hatsune

**Hatsune 是一个以 Slang 为中心的 C++23 / Vulkan 1.4 渲染框架。** 它负责资源管理、着色器编译、命令录制与同步。帧如何组织、绘制顺序如何安排、采用哪种渲染算法，由渲染器决定。

> Hatsune 直接修改自 [Daxa](https://github.com/Ipotrick/Daxa)，是独立维护的分支，不是 Daxa 官方发行版。详见[上游来源](UPSTREAM.md)和 [MIT 许可证](LICENSE)。
>
> Hatsune is a Slang-first C++23 framework for Vulkan 1.4. It is an independent, modified fork of Daxa by Patrick Ahrens (Ipotrick) and contributors, not an official Daxa release.

[快速开始](#快速开始) · [示例](examples/README.md) · [集成到项目](docs/build.md) · [Slang](docs/slang.md) · [TaskGraph](docs/task-graph.md)

## 编写渲染器的方式

- **从 Slang 定义参数。** 构建时从入口反射生成 C++ 参数类型和内嵌 SPIR-V。也可以使用运行时编译、缓存与热重载。公共 API 只提供 C++，源码着色器只支持 Slang。
- **直接访问 GPU 资源。** 光栅和计算使用 Shader Object，光追使用 `VkPipeline` 和 Shader Binding Table。三者共享 Bindless 描述符堆、Buffer Device Address 和 Push Data。
- **按需使用 TaskGraph。** 可以手动录制和提交命令，也可以只把部分工作交给图管理依赖、同步与临时资源。图内仍然使用同一套命令录制 API。

例如，[Hello Triangle](examples/02_hello_triangle/main.cpp) 在 C++ 中定义顶点并上传一次。每帧只传入缓冲区地址、宽高比和时间：

```cpp
pass.set_pipeline(pipeline);
pass.push_data(vs::Params{
    .vertices = vertex_address,
    .aspect = float(extent.x) / extent.y,
    .seconds = float(glfwGetTime()),
});
pass.draw({.vertex_count = std::size(vertices)});
```

`vs::Params` 由 [triangle.slang](examples/02_hello_triangle/triangle.slang) 生成。顶点着色器用 `SV_VertexID` 索引 `params.vertices`，不需要单独声明 Vulkan 顶点输入状态。

## 快速开始

运行前请先检查[设备与构建要求](docs/build.md)。**仅支持 Vulkan 1.4 还不够**：设备还需支持 `VK_EXT_descriptor_heap`、`VK_EXT_shader_object` 等特性。Mesh Shader 和光追按需检测。

默认预设需要 C++23 编译器、CMake 3.28+、Ninja、现代 Vulkan SDK、VMA、Slang 和 Python 3.9+。以下命令在 Linux 上构建并运行第一个离屏示例，不需要窗口或光追硬件：

```sh
git clone https://github.com/Virtual-Graphics/Hatsune.git
cd Hatsune
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_hello_slang
./build/hatsune/examples/01_hello_slang/hatsune_hello_slang build/mandelbrot.ppm
```

打开 `build/mandelbrot.ppm` 查看 GPU 生成的分形图像。要构建全部已启用的示例并运行回归测试：

```sh
cmake --build --preset hatsune
ctest --preset hatsune
```

## 示例学习路线

[示例目录](examples/README.md)按推荐学习顺序编号，每个示例都可以单独构建。前四个示例直接使用 Hatsune，不依赖统一的应用框架。

| 示例 | 重点 |
| --- | --- |
| [01 · Hello Slang](examples/01_hello_slang/README.md) | 编译计算着色器，生成图像并读回 CPU |
| [02 · Hello Triangle](examples/02_hello_triangle/README.md) | GLFW、交换链、C++ 顶点数据与 Vertex Pulling |
| [03 · Bindless Scene](examples/03_bindless_scene/README.md) | 在一次绘制中为不同实例选择纹理 |
| [04 · TaskGraph](examples/04_task_graph/README.md) | 对照同一 Bloom 效果的手动、图与混合提交 |
| [05 · GPU Particles](examples/05_gpu_particles/README.md) | 跨帧保留粒子状态，回放任务图 |
| [06 · GPU Driven](examples/06_gpu_driven/README.md) | GPU 剔除、可见列表与间接绘制 |
| [07 · Orrery](examples/07_realtime_renderer/README.md) | 实时场景、帧槽、热重载和 HDR 后处理 |
| [08 · Mesh Shading](examples/08_mesh_shading/README.md) | Meshlet 生成与 Task Shader 剔除 |
| [09 · Ray Tracing](examples/09_ray_tracing/README.md) | 对照 TraceRays、Ray Query 与 SBT 材质选择 |

## 集成到项目

Hatsune 可以独立使用，不依赖 VulcalEngine 或 Vulchovy。支持 `add_subdirectory`、`FetchContent` 和安装后的 `find_package`。例如，项目已有 `my_app` 目标，只需要预编译着色器和手动命令录制：

```cmake
find_package(Hatsune CONFIG REQUIRED COMPONENTS core)
target_link_libraries(my_app PRIVATE hatsune::core)
```

需要任务调度时加入 `task_graph` 组件并链接 `hatsune::task_graph`；需要运行时 Slang 编译时加入 `shader_manager` 组件并链接 `hatsune::shader_manager`。两个模块彼此独立。完整接入步骤见[构建与集成](docs/build.md)，也可以直接查看[独立 CMake 工程](tests/consumer/)。

## 开发指南

- [Slang 与宿主程序](docs/slang.md)：生成 C++ 参数与缓冲区结构体、离线 SPIR-V、运行时编译、缓存与热重载。
- [TaskGraph](docs/task-graph.md)：声明访问、绑定参数、图回放、手动提交与外部同步。
- [窗口与交换链](docs/presentation.md)：表面查询、像素尺寸和呈现。
- [测试指南](tests/README.md)：按框架、示例与设备能力筛选测试，开启 Vulkan 同步验证。

项目仍在开发中，不承诺旧 API、ABI 或磁盘缓存兼容。运行中的热重载会保留有效管线，拒绝不兼容的着色器修改。与上游 Daxa 的主要差异见[迁移记录](docs/migration.md)。
