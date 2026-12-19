# 构建与集成

## 从源码构建

- 核心库：C++23 编译器、CMake 3.28+、含 `VK_EXT_descriptor_heap` 和 `VK_EXT_shader_object` 头文件的 Vulkan 1.4 SDK、VMA 的 `vk_mem_alloc.h`。
- 默认预设：Ninja、提供 `slang::slang` 的 Slang CMake 包、`slangc` 和 Python 3.9+。生成头文件只使用 Python 标准库。
- 窗口模式：GLFW 3.4+ 和相应的原生后端。Linux 可使用 X11 或 `wayland-client`。不需要窗口时可直接运行离屏示例。

Linux 下先加载 Vulkan SDK 环境，确认 `VULKAN_SDK` 已设置。已验证的组合为 GCC 16、Vulkan SDK 1.4.357.1 和 Slang 2026.13.1。在仓库根目录执行：

```sh
cmake --preset hatsune
cmake --build --preset hatsune
ctest --preset hatsune
```

`hatsune` 是 Debug 预设。将三条命令中的 `hatsune` 换成 `release` 可构建和测试 Release。

如需单独运行示例，见[示例目录](../examples/README.md)。按模块筛选测试或开启同步验证，见[测试指南](../tests/README.md)。

## 设备要求

运行设备必须支持 Vulkan 1.4、`VK_EXT_descriptor_heap`（至少 256 字节 Push Data）、`VK_EXT_shader_object`、Shader Draw Parameters 和 `drawIndirectCount`；不提供旧描述符集或传统图形、计算管线回退。Mesh/Task Shader 和光追按设备能力单独检测。`try_choose_device()` 与创建设备共用同一套堆布局检查：`DeviceInfo::max_allowed_*` 受资源 ID 位宽和实际堆容量约束，不再受传统描述符集上限约束。

## 作为子项目使用

```cmake
add_subdirectory(Hatsune)
target_link_libraries(my_app PRIVATE hatsune::task_graph hatsune::shader_manager)
```

| CMake 目标 | 公共入口 | 用途 |
| --- | --- | --- |
| `hatsune::core` | `<hatsune/hatsune.hpp>` | 实例、设备、资源、命令、提交、BLAS/TLAS、管线和 SBT；接受预编译 SPIR-V |
| `hatsune::task_graph` | `<hatsune/utils/task_graph.hpp>` | 任务依赖、临时资源、同步和多队列调度 |
| `hatsune::shader_manager` | `<hatsune/utils/pipeline_manager.hpp>` | `PipelineManager`，运行时 Slang 编译、缓存与热重载 |

后两个目标分别依赖 `hatsune::core`，彼此独立。`HATSUNE_BUILD_TASK_GRAPH` 和 `HATSUNE_BUILD_SHADER_MANAGER` 默认开启。`HATSUNE_BUILD_TESTS`、`HATSUNE_BUILD_EXAMPLES` 仅在顶层构建时默认开启。只有两个开关都开启时，才会注册已构建示例的测试。关闭 `HATSUNE_BUILD_EXAMPLES` 后，框架测试不会再引入示例目标。

公共描述直接使用 `std::span`、`std::optional` 和 `std::variant`。`device.device_memory_report()` 一次返回持有资源列表和 `MemoryBlock` 句柄的 `DeviceMemoryReport`，无需预先查询数量或分配输出数组。采集这份调试快照时，调用方须避免并发创建或销毁资源。

## 仅离线编译着色器

构建时仍需 `slangc` 与 Python，但程序运行时无需再加载 Slang。`HATSUNE_BUILD_OFFLINE` 控制示例和测试的离线版本，默认跟随首次配置的 `HATSUNE_BUILD_SHADER_MANAGER`。关闭运行时编译并单独开启离线版本时，可构建 [01–06、08 和离线光追示例](../examples/README.md)以及提供离线变体的框架测试，不构建 07 实时渲染示例。02 仍需 GLFW；04–06、08 和 09 的手动路径不依赖 TaskGraph。离线光追程序名为 `hatsune_ray_tracing_offline`，命令行参数与运行时版本相同。

```sh
cmake -S . -B build/offline -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DHATSUNE_BUILD_SHADER_MANAGER=OFF -DHATSUNE_BUILD_OFFLINE=ON
cmake --build build/offline -j3
ctest --test-dir build/offline -L offline --output-on-failure
```

## 仅构建核心库及其测试

这种配置无需 Slang 或 Python：

```sh
cmake -S . -B build/core-only -G Ninja \
  -DHATSUNE_BUILD_SHADER_MANAGER=OFF -DHATSUNE_BUILD_TASK_GRAPH=OFF \
  -DHATSUNE_BUILD_OFFLINE=OFF -DHATSUNE_BUILD_EXAMPLES=OFF -DHATSUNE_BUILD_TESTS=ON
cmake --build build/core-only -j3
ctest --test-dir build/core-only --output-on-failure
```
