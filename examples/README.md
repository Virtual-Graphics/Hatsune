# Hatsune 示例 · 推荐学习顺序

编号表示学习顺序，不代表代码依赖。每个示例都有独立的构建目标。第一次接触 Hatsune，建议从 **01** 开始；只想了解 TaskGraph 的边界，可以直接对照 **04** 的三种实现。

在仓库根目录执行（[构建要求](../docs/build.md)）：

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_hello_slang
./build/hatsune/examples/01_hello_slang/hatsune_hello_slang build/mandelbrot.ppm
```

## 学习路线

| 示例 | 观察什么 | 执行方式 | 构建目标 |
| --- | --- | --- | --- |
| [01 · Hello Slang](01_hello_slang/README.md) | 用一个计算入口生成分形图像 | 手动 | `hatsune_hello_slang` |
| [02 · Hello Triangle](02_hello_triangle/README.md) | 在 C++ 中定义顶点，使用 Vertex Pulling 绘制到 GLFW 窗口 | 手动 | `hatsune_hello_triangle` |
| [03 · Bindless Scene](03_bindless_scene/README.md) | 一次 Draw 中的设备地址与纹理选择 | 手动 | `hatsune_bindless_scene` |
| [04 · TaskGraph](04_task_graph/README.md) | 给同一幅霓虹图案加 Bloom，对比同步和临时资源 | 手动 / 图 / 混合 | `hatsune_task_graph_bloom` |
| [05 · GPU Particles](05_gpu_particles/README.md) | 持久粒子位置、逐步清空的密度图和图回放 | 手动 / 图 | `hatsune_gpu_particles` |
| [06 · GPU Driven](06_gpu_driven/README.md) | GPU 剔除、压缩可见列表、生成间接绘制命令 | 手动 / 图 | `hatsune_gpu_driven` |
| [07 · Orrery](07_realtime_renderer/README.md) | 把场景、帧槽、热重载与 HDR 渲染结合起来 | 手动上传 + 图 | `hatsune_realtime_renderer` |
| [08 · Mesh Shading](08_mesh_shading/README.md) | 用 Task Shader 剔除地形网格簇，比较直接 Mesh 发射与 payload 路径 | 手动 / 图 | `hatsune_mesh_shading` |
| [09 · Ray Tracing](09_ray_tracing/README.md) | 同一个三角形的 TraceRays、Ray Query、SBT 与材质 | 手动 / 图 | `hatsune_ray_tracing`、`hatsune_ray_tracing_offline` |

08 和 09 是独立的硬件能力专题。没有 Mesh/Task Shader 支持时可以跳过 08，光追并不依赖它。

## 如何选构建方式

- **默认预设**开启 `HATSUNE_BUILD_EXAMPLES`。01–06 和 08 使用构建时生成的 Slang 参数和内嵌 SPIR-V，要求 `HATSUNE_BUILD_OFFLINE=ON`，不链接运行时 Slang。修改着色器后重新构建对应目标。
- **没有窗口环境**：02 需要 GLFW 3.4+ 和受支持的原生后端，找不到时跳过该目标。07 可用 `--capture`，其余示例不需要窗口。
- **不用 TaskGraph**：关闭 `HATSUNE_BUILD_TASK_GRAPH` 后，04–06、08 和 09 的手动路径仍可用。08 的 Task Shader 是 GPU 着色器阶段，不要求使用 TaskGraph。07 需要 TaskGraph 和运行时 `hatsune::shader_manager`。09 另需支持相应光追能力的设备。
- **从现有渲染器接入**：先看 [04 的 `mixed()`](04_task_graph/task_graph.cpp)如何连接图内外的提交，再看 [07 的帧槽](07_realtime_renderer/window.cpp)如何决定何时等待和重建图。

## 示例的组织约定

- 每个 `xx_example_name/` 自带 `CMakeLists.txt`、`README.md`、源码、着色器和 `tests/`。目录编号不写入目标名。只在[示例入口](CMakeLists.txt)按模块注册目录。
- 01–04 不使用示例运行框架。后续示例按需选择 [common/](common/) 的独立工具，例如 `hatsune_examples::ppm`。不提供强制基类、统一帧系统或自动提交。GLFW 等依赖只由用到它们的示例私有链接。
- 需要对比时，在同一目录共享算法、数据和着色器，分开写 `manual.cpp` 和 `task_graph.cpp`。不用为每个渲染器维护两份实现，也不在两条路径之上再封装一层渲染 API。
- 同时开启 `HATSUNE_BUILD_EXAMPLES` 和 `HATSUNE_BUILD_TESTS` 时，示例在各自目录注册回归。构建全部目标后执行 `ctest --preset hatsune -L example`。框架自身的测试见[根目录 tests](../tests/README.md)。
