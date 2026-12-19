# Hatsune

**Hatsune 是在 [Daxa](https://github.com/Ipotrick/Daxa) 源码上直接修改的独立分支，不是 Daxa 官方发行版。**

Hatsune is an independent fork of Daxa by Patrick Ahrens (Ipotrick) and contributors. It is not an official release of Daxa. See [upstream provenance](UPSTREAM.md) and the original [MIT license](LICENSE).

Hatsune 是面向 Vulkan 1.4 的 C++23 框架。公共接口只有 C++，源码着色器只支持 Slang。不依赖 VulcalEngine 或 Vulchovy，也不在 Daxa 之上再封装一层 RHI。

Graphics 和 Compute 使用 **Shader Object**，光追使用 `VkPipeline` 和 SBT。三者共享 Bindless 描述符堆、Buffer Device Address 和 Push Data。可以直接录制命令，也可以用 [TaskGraph](docs/task-graph.md) 管理跨任务依赖、同步与临时资源。帧管理、绘制顺序和渲染算法由应用决定。

[![Orrery：用 Hatsune 离屏渲染的机械星盘与落日湖面](examples/realtime_renderer/preview.webp)](examples/realtime_renderer/README.md)

## 快速开始

默认构建需要 C++23、CMake 3.28+、Ninja、现代 Vulkan 1.4 SDK、VMA、Slang 和 Python 3.9+。先检查[构建依赖与设备要求](docs/build.md)，再从仓库根目录运行：

```sh
cmake --preset hatsune
cmake --build --preset hatsune
./build/hatsune/examples/realtime_renderer/hatsune_realtime_renderer --capture build/orrery.ppm
```

打开 `build/orrery.ppm` 查看 1280×720 的渲染结果。离屏路径不需要窗口、外部模型或光追硬件。构建时找到受支持的 GLFW 3.4+ 后端时，去掉 `--capture build/orrery.ppm` 即可进入交互窗口。

## 示例

| 示例 | 从中可以学到什么 |
| --- | --- |
| [Orrery · 实时渲染](examples/realtime_renderer/README.md) | 显式上传、TaskGraph 回放、HDR 光栅化、计算后处理、窗口呈现与离屏读回 |
| [三角形光追](examples/ray_tracing/README.md) | 用同一个场景对比 TraceRays 与 Ray Query、手动同步与 TaskGraph 调度 |

见[示例目录](examples/README.md)了解各目标的依赖、运行方式与代码入口。

## 开发指南

- [构建与集成](docs/build.md)：设备能力、CMake 目标、作为子项目使用、离线与仅核心构建。
- [Slang 与宿主程序](docs/slang.md)：生成 C++ 参数、离线 SPIR-V、运行时编译、缓存与热重载。
- [TaskGraph](docs/task-graph.md)：声明访问、绑定参数、图回放、手动提交与外部同步。
- [窗口与交换链](docs/presentation.md)：表面查询、像素尺寸和呈现。
- [测试指南](tests/README.md)：用 `ctest --preset hatsune` 执行回归，或按框架、示例与设备能力筛选。

开发阶段不承诺旧 API、ABI 或磁盘缓存兼容。运行中的热重载则会保留有效管线，拒绝不兼容的着色器修改。项目沿革见[上游来源](UPSTREAM.md)与[迁移记录](docs/migration.md)。
