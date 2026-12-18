# Hatsune

**Hatsune 是在 [Daxa](https://github.com/Ipotrick/Daxa) 源码上直接修改的独立分支，不是 Daxa 官方发行版。**

Hatsune is an independent fork of Daxa by Patrick Ahrens (Ipotrick) and contributors. It is not an official release of Daxa. See [upstream provenance](UPSTREAM.md) and the original [MIT license](LICENSE).

Hatsune 是面向 Vulkan 1.4 的 C++23 框架。公共接口只有 C++，源码着色器只支持 Slang。不依赖 VulcalEngine 或 Vulchovy，也不在 Daxa 之上再封装一层 RHI。

Graphics 和 Compute 使用 **Shader Object**，Ray Tracing 使用专用 `VkPipeline` 和 SBT。三者共享 Bindless 描述符堆、Buffer Device Address 和 Push Data。TaskGraph 可以调度计算、复制、加速结构构建与光追。详见[迁移进度](HATSUNE.md)。

运行设备必须支持 Vulkan 1.4、`VK_EXT_descriptor_heap`（至少 256 字节 Push Data）、`VK_EXT_shader_object` 和 Shader Draw Parameters；不提供旧描述符集或传统图形、计算管线回退。光追按设备能力单独检测。

## 构建与运行

在仓库根目录运行。需要 CMake 3.28+、Ninja、C++23 编译器、含以上扩展头文件的 Vulkan 1.4 SDK 和 `vk_mem_alloc.h`。默认还需要提供 `slang::slang` 的 Slang CMake 包。Linux 下先加载 Vulkan SDK 环境，确认 `VULKAN_SDK` 已设置。开发环境使用 GCC 16、Vulkan SDK 1.4.357.1 和 Slang 2026.13.1。

```sh
cmake --preset hatsune
cmake --build --preset hatsune
ctest --preset hatsune
```

`hatsune` 是 Debug 预设。将三条命令中的 `hatsune` 换成 `release` 可构建和测试 Release。

### 着色器与参数

公共类型 `RasterPipeline` 和 `ComputePipeline` 持有 Shader Object，光栅状态在绑定时动态设置。Slang 中的 `[[vk::binding]]` 由 Vulkan 在创建着色器时映射到设备的资源堆或采样器堆，不需要用户分配描述符集。Slang 仍用 `[[vk::push_constant]]` 声明参数块，命令端使用 `vkCmdPushDataEXT`：

```cpp
// 创建时指定 .push_data_size = sizeof(Params)，须为 4 的倍数且不超过 256。
recorder.set_pipeline(compute);
recorder.push_data(params);
recorder.dispatch({1, 1, 1});
```

[离屏回归](tests/shader_objects/main.cpp) 用三角形填满颜色附件，通过独立图像视图和采样器读出 `39`，再通过存储图像写入 `46`，同时验证 `BufferId` 到设备地址的映射。

### 无窗口光追示例

```sh
rt=./build/hatsune/examples/ray_tracing/hatsune_ray_tracing
"$rt"                   # 显式命令 + TraceRays
"$rt" --query           # 显式命令 + Compute Ray Query
"$rt" --graph           # TaskGraph + TraceRays
"$rt" --graph --query   # TaskGraph + Compute Ray Query
```

[示例](examples/ray_tracing/main.cpp) 构建一个三角形的 BLAS 和含一个实例的 TLAS。[同一份 Slang 源码](examples/ray_tracing/triangle.slang) 通过 `hatsune::TlasId` 访问场景，通过设备地址写回结果。两条射线分别穿过三角形中心和外侧，预期输出：

```text
TraceRays: hit=39 miss=7
RayQuery: hit=39 miss=7
```

[TaskGraph 版本](examples/ray_tracing/graph.cpp) 用两个 `AccelerationStructureBuildTask` 分别构建 BLAS 和 TLAS。两者都声明 `.reads_writes(scratch)`，由图安排同一块 scratch 的复用。随后图调度光追、复制和主机读取，不需要手写屏障。管线任务还声明读取 SBT。**遍历 TLAS 的任务必须同时声明读取它引用的 BLAS**：图无法从实例中的 GPU 地址推断依赖，遗漏后可能提前复用 BLAS 所占的显存。

`--graph` 只编译一次图。首次执行后，示例用 `set_buffer()` 换入向右平移的三角形顶点，再次执行并验证读回值从 `[39, 7]` 变为 `[7, 39]`。默认 BLAS/TLAS 是临时资源，允许按生命周期复用显存。加上 `--persistent` 可保留两者的存储；两种模式都会在顶点变化后重新构建加速结构。

光追始终是核心 API 的一部分，不需要打开编译选项。示例分别通过 `Instance::try_choose_device()` 请求 `RAY_TRACING_PIPELINE` 或 `RAY_QUERY`，不要求两者同时存在。找不到满足条件的设备时返回 `77`，CTest 将对应测试标为跳过。无 GPU 时可以单独运行 CPU 测试。

```sh
ctest --preset hatsune -LE gpu  # 只验证 SBT 布局与记录选择
ctest --preset hatsune -L rt -V # 显式命令与 TaskGraph 光追回归
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_LAYER_VALIDATE_SYNC=1 ctest --preset hatsune -V
```

最后一条命令需要安装 Vulkan 验证层。GPU 测试也会检查输出中的 `VUID-` 和 `SYNC-HAZARD`，避免只看进程退出码而漏掉验证错误。

### 等待一张图完成

`TaskGraph::execute()` 异步提交，返回 `TaskGraphExecution`，记录本次执行在每条使用过的队列上的最后一个提交序号。CPU 读回前既要在图中声明 `.host.reads(...)`，也要等待提交完成。无需等待整个设备空闲。

```cpp
auto const execution = graph.execute({});
execution.wait(device);
```

如果消费者是后续 GPU 提交，可以不阻塞 CPU，直接把 `execution.submissions.span()` 传给 `CommandSubmitInfo::wait_queue_submit_indices`。见[跨队列回归](tests/task_graph_submission/main.cpp)。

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

后两个目标分别依赖 `hatsune::core`，彼此独立。`HATSUNE_BUILD_TASK_GRAPH` 和 `HATSUNE_BUILD_SHADER_MANAGER` 默认开启。`HATSUNE_BUILD_TESTS`、`HATSUNE_BUILD_EXAMPLES` 仅在顶层构建时默认开启。开启测试时，光追回归会复用示例程序，即使关闭了独立示例目标的构建。

生产环境可以关闭 `HATSUNE_BUILD_SHADER_MANAGER`，仅使用预编译的 SPIR-V，不链接 Slang 编译器。下面的配置同时关闭 TaskGraph，仅保留核心库与 CPU 测试：

```sh
cmake -S . -B build/core-only -G Ninja \
  -DHATSUNE_BUILD_SHADER_MANAGER=OFF -DHATSUNE_BUILD_TASK_GRAPH=OFF \
  -DHATSUNE_BUILD_EXAMPLES=OFF -DHATSUNE_BUILD_TESTS=ON
cmake --build build/core-only -j3
ctest --test-dir build/core-only --output-on-failure
```

## 从代码开始

- [Slang + TaskGraph](tests/slang_task_graph/main.cpp)：文件、内联源码、Bindless `BufferId` 三种路径。GPU 写入并复制 64 个整数，CPU 逐项检查 `3 * i + 39`。
- [Slang 诊断](tests/slang_diagnostics/main.cpp)：拒绝错误扩展名、缺失源码、缺失入口和不匹配的着色器阶段，随后继续编译有效入口。
- [SBT 布局](tests/sbt_layout/main.cpp)：乱序着色器组、多个 RayGen、空区域和记录偏移边界，不依赖 GPU。
