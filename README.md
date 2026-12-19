# Hatsune

**Hatsune 是在 [Daxa](https://github.com/Ipotrick/Daxa) 源码上直接修改的独立分支，不是 Daxa 官方发行版。**

Hatsune is an independent fork of Daxa by Patrick Ahrens (Ipotrick) and contributors. It is not an official release of Daxa. See [upstream provenance](UPSTREAM.md) and the original [MIT license](LICENSE).

Hatsune 是面向 Vulkan 1.4 的 C++23 框架。公共接口只有 C++，源码着色器只支持 Slang。不依赖 VulcalEngine 或 Vulchovy，也不在 Daxa 之上再封装一层 RHI。

Graphics 和 Compute 使用 **Shader Object**，Ray Tracing 使用专用 `VkPipeline` 和 SBT。三者共享 Bindless 描述符堆、Buffer Device Address 和 Push Data。TaskGraph 可以调度光栅、计算、复制、加速结构构建与光追。详见[迁移进度](HATSUNE.md)。

运行设备必须支持 Vulkan 1.4、`VK_EXT_descriptor_heap`（至少 256 字节 Push Data）、`VK_EXT_shader_object`、Shader Draw Parameters 和 `drawIndirectCount`；不提供旧描述符集或传统图形、计算管线回退。Mesh/Task Shader 和光追按设备能力单独检测。`try_choose_device()` 与创建设备共用同一套堆布局检查：`DeviceInfo::max_allowed_*` 受资源 ID 位宽和实际堆容量约束，不再受传统描述符集上限约束。

开发阶段不承诺旧 API、ABI 或磁盘缓存兼容。旧缓存失效后重新编译；这与运行中的热重载保护是两件事。宿主仍在使用原参数布局时，不会用布局不匹配的着色器替换当前管线。

## 构建与运行

在仓库根目录运行。需要 CMake 3.28+、Ninja、C++23 编译器、含以上扩展头文件的 Vulkan 1.4 SDK 和 `vk_mem_alloc.h`。默认构建还需要提供 `slang::slang` 的 Slang CMake 包、`slangc` 和 Python 3.9+（仅在构建期使用标准库生成头文件）。Linux 下先加载 Vulkan SDK 环境，确认 `VULKAN_SDK` 已设置。开发环境使用 GCC 16、Vulkan SDK 1.4.357.1 和 Slang 2026.13.1。

```sh
cmake --preset hatsune
cmake --build --preset hatsune
ctest --preset hatsune
```

`hatsune` 是 Debug 预设。将三条命令中的 `hatsune` 换成 `release` 可构建和测试 Release。

### 实时渲染示例：Orrery

![Hatsune 离屏渲染的机械星盘、悬浮晶体和落日湖面](examples/realtime_renderer/preview.webp)

[实时示例](examples/realtime_renderer/)使用 TaskGraph 和运行时 Slang，不需要光追硬件或外部模型。窗口模式需要带对应原生后端的 GLFW 3.4+。未找到 GLFW 时仍可构建、离屏渲染和运行像素测试。

```sh
renderer=./build/hatsune/examples/realtime_renderer/hatsune_realtime_renderer
"$renderer"                        # 交互窗口
"$renderer" --capture orrery.ppm   # 无窗口，输出 1280×720 的初始画面
ctest --preset hatsune -L realtime -V
```

左键拖动或 `WASD` 环绕，滚轮缩放，`Q` / `E` 调整曝光，空格暂停动画，`R` 重置视图，`Esc` 退出。窗口运行时可编辑 `.slang` 文件，编译失败会保留当前管线。修改参数布局或计算工作组大小后需要重新构建宿主程序。

[渲染图](examples/realtime_renderer/renderer.cpp)先上传物体姿态，再绘制 HDR 场景和天空，用计算着色器做色调映射，最后选择窗口合成或离屏读回。[窗口循环](examples/realtime_renderer/window.cpp)管理两个可复用的帧槽。每个槽持有自己的图和完成信号，不依赖交换链返回的图像索引。动态渲染的 `CLEAR`、`LOAD` 和绘制命令由示例显式录制，TaskGraph 根据声明的资源访问安排同步。

### 着色器与参数

公共类型 `RasterPipeline` 和 `ComputePipeline` 持有 Shader Object，光栅状态在绑定时动态设置。Slang 中的 `[[vk::binding]]` 由 Vulkan 在创建着色器时映射到设备的资源堆或采样器堆，不需要用户分配描述符集。Slang 仍用 `[[vk::push_constant]]` 声明参数块，命令端使用 `vkCmdPushDataEXT`：

```cpp
// 创建时指定 .push_data_size = sizeof(Params)，须为 4 的倍数且不超过 256。
recorder.set_pipeline(compute);
recorder.push_data(params);
recorder.dispatch({1, 1, 1});
```

[离屏回归](tests/shader_objects/main.cpp) 用三角形填满颜色附件，通过独立图像视图和采样器读出 `39`，再通过存储图像写入 `46`，同时验证 `BufferId` 到设备地址的映射。

[Mesh/Task 回归](tests/mesh_shader/main.cpp) 在一次动态渲染中依次执行直接 Mesh 绘制、间接 Task + Mesh 绘制和带计数的间接 Mesh 绘制。三个像素应分别读回 `39, 46, 39`，用于检查 Task 的 payload 传递，以及切回纯 Mesh 时是否已解绑 Task。运行时 Slang 和离线 SPIR-V 使用同一套检查。

### 从 Slang 生成 C++ 类型和离线 SPIR-V

在 `add_subdirectory(Hatsune)` 之后，可以对同一个目标多次调用 `hatsune_compile_shader`，每个入口给一个唯一的 `NAME`：

```cmake
target_link_libraries(my_app PRIVATE hatsune::core)
hatsune_compile_shader(my_app NAME fill SOURCE fill.slang ENTRY fill
    DEFINES USE_BINDLESS=1 USE_IMAGE=0 INCLUDE_DIRECTORIES shaders)
```

`SOURCE` 相对调用者的源码目录。`slangc` 编译 SPIR-V 1.6 并输出反射和 include 依赖；[生成器](tools/slang_codegen.py) 在构建目录生成两份头文件。只需要宿主布局时包含 `<hatsune_shaders/fill.hpp>`；离线版本包含 `<hatsune_shaders/fill.spv.hpp>`，它同时提供布局和内嵌字节码。以 [fill.slang](tests/slang_task_graph/fill.slang) 为例：

```cpp
#include <hatsune_shaders/fill.spv.hpp>
namespace fill = hatsune::shaders::fill;

auto pipeline = device.create_compute_pipeline({
    .shader_info = fill::shader_info(),
    .push_data_size = fill::push_data_size,
});
recorder.set_pipeline(pipeline);
recorder.push_data(fill::Params{.destination = output}); // output 是 BufferId
recorder.dispatch({64 / fill::thread_group_size[0], 1, 1});
```

`Params` 由单个全局 `[[vk::push_constant]] ConstantBuffer<T>` 生成。支持 32/64 位整数和浮点、向量、浮点矩阵、嵌套结构、定长多维数组、设备指针、`BufferId`、`ImageViewId`、`SamplerId` 和 `TlasId`。生成器逐层验证偏移、大小和数组步长，允许 C++ 尾部对齐填充；如果 Slang 把下一个字段放进了嵌套结构的尾部填充，或布局无法确认，生成器会报错而不生成错误的 C++ 类型。无参数块时生成 `push_data_size = 0` 和 `push_layout = ""`，不生成 `Params`。`heap_bindings` 列出该入口使用的堆绑定编号，`source_entry` 是 Slang 入口名；`shader_info()` 使用 SPIR-V 的入口名 `main`。

运行时编译与离线编译都使用标量布局，矩阵默认列主序。`ShaderMatrix` 用 `matrix(row, column)` 访问，索引顺序和 Slang 的 `matrix[row][column]` 一致。Slang JSON 不含显式主序，生成器从对应 SPIR-V 参数块读取矩阵装饰，检查步长；无法取得装饰时不猜测。见[运行时与离线读回测试](tests/slang_layout/main.cpp)。

### 运行时编译与布局校验

运行时编译需要链接 `hatsune::shader_manager`，生成的头文件只需选用布局版本。将同一计算入口的 `push_layout`、`thread_group_size` 和 `push_data_size` 一起传给 `PipelineManager`，并保持编译宏与构建期一致：

```cpp
#include <hatsune/utils/pipeline_manager.hpp>
#include <hatsune_shaders/fill.hpp>
namespace fill = hatsune::shaders::fill;

auto manager = hatsune::PipelineManager({.device = device, .root_paths = {"shaders"}});
auto result = manager.add_compute_pipeline({
    .source = hatsune::ShaderFile{"fill.slang"},
    .entry_point = fill::source_entry,
    .defines = {{"USE_BINDLESS", "1"}, {"USE_IMAGE", "0"}},
    .expected_push_layout = fill::push_layout,
    .expected_thread_group_size = fill::thread_group_size,
    .push_data_size = fill::push_data_size,
});
```

编译器会检查 Push Data 范围，声明的大小也参与缓存键计算。传入 `expected_push_layout` 后，首次编译和命中磁盘缓存时都会按入口核对字段名、顺序、偏移、类型、数组长度和步长、矩阵维度和主序。布局不匹配时，即使总大小不变也会报错，诊断指出阶段和首个不同的字段。**传入空字符串要求没有参数块；省略该字段则不指定构建期布局**。图形和光追通过各阶段的 `ShaderCompileInfo` 指定同一选项。校验不跟踪指针所指缓冲区的内部布局。

`expected_thread_group_size` 校验计算入口的 `[numthreads(x, y, z)]`，不是硬件子组大小。首次编译和缓存命中都会逐轴比较；即使线程总数相同，`8×4×1` 和 `4×8×1` 也不兼容。省略它时，首次成功编译确定热重载的工作组大小，不会验证构建期的派发假设。

无论是否指定构建期布局，`reload_all()` 和 `reload_all_parallel()` 都会对照正在使用的管线检查各阶段布局及计算工作组大小。遇到不兼容的变更时返回 `PipelineReloadError` 并保留原管线；并行重载中，其他兼容的管线仍可更新。要采用新的参数布局或工作组大小，请重新生成头文件并构建宿主程序。见[布局测试](tests/slang_layout/main.cpp)和[热重载测试](tests/slang_reload/main.cpp)。

### 在 TaskGraph 里绑定生成的参数

[计算任务](tests/slang_task_graph/main.cpp)直接使用生成的 `fill::Params`。创建任务时声明访问，执行时才解析资源，因此图回放不会把首次录制的地址写死：

```cpp
// output 是图内的 TaskBufferView，pipeline 的生命周期覆盖图执行。
graph.add_task(hatsune::ComputeTask("fill").writes(output).executes(
    [output, &pipeline](hatsune::TaskInterface ti) {
        fill::Params params{};
        ti.bind(params.destination, output);
        ti.recorder.set_pipeline(pipeline);
        ti.recorder.push_data(params);
        ti.recorder.dispatch({64 / fill::thread_group_size[0], 1, 1});
    }));
```

`bind` 根据目标字段的 C++ 类型选用 `BufferId` 或缓冲区 `DeviceAddress`，也支持 `ImageViewId` 和 `TlasId`。图像默认沿用原视图类型，也可以显式指定，例如 `.writes(hatsune::ImageViewType::REGULAR_2D, output)`。对嵌套字段和数组元素可直接传入 `params.items[i].buffer`。`DeviceAddress` 仍是 `u64` 别名，不能靠重载区分普通 64 位整数和地址。采样器等非图资源直接赋值，图的读写依赖、阶段和同步范围仍由任务声明决定，不从字段推断。

`.reads()`、`.writes()` 等使用任务的默认阶段，也可以把 `TaskStages` 放在第一个参数。`.samples()` 只接受图像。需要逐 mip 视图时，先取 `auto slice = image.mips(1, 2);`，再声明 `.samples(slice).as_mip_array()`。执行时用 `ti.bind(field, slice, i)` 访问切片内第 `i` 个视图。

`.executes()` 消耗任务并将回调交给图，可以捕获 `std::unique_ptr` 等只移动对象。回放复用同一份回调，图释放时销毁捕获；引用捕获的生命周期仍由调用者负责。见[图回放测试](tests/task_graph_replay/main.cpp)。

### 无窗口光追示例

```sh
rt=./build/hatsune/examples/ray_tracing/hatsune_ray_tracing
"$rt"                   # 显式命令 + TraceRays
"$rt" --query           # 显式命令 + Compute Ray Query
"$rt" --graph           # TaskGraph + TraceRays
"$rt" --graph --query   # TaskGraph + Compute Ray Query
"$rt" --materials       # 两个实例使用不同的 Hit Group
"$rt" --graph --materials --indirect  # 图内复制发射参数，间接发射三条射线
```

[示例](examples/ray_tracing/main.cpp) 构建一个三角形的 BLAS 和含一个实例的 TLAS。[同一份 Slang 源码](examples/ray_tracing/triangle.slang) 通过 `hatsune::TlasId` 访问场景，通过设备地址写回结果。两条射线分别穿过三角形中心和外侧，预期输出：

```text
TraceRays: hit=39 miss=7
RayQuery: hit=39 miss=7
```

[TaskGraph 版本](examples/ray_tracing/graph.cpp) 用两个 `AccelerationStructureBuildTask` 分别构建 BLAS 和 TLAS。两者都声明 `.reads_writes(scratch)`，由图安排同一块 scratch 的复用。随后图调度光追、复制和主机读取，不需要手写屏障。管线任务还声明读取 SBT。**遍历 TLAS 的任务必须同时声明读取它引用的 BLAS**：图无法从实例中的 GPU 地址推断依赖，遗漏后可能提前复用 BLAS 所占的显存。

`--graph` 只编译一次图。首次执行后，示例用 `set_buffer()` 换入向右平移的三角形顶点，再次执行并验证读回值从 `[39, 7]` 变为 `[7, 39]`。默认 BLAS/TLAS 是临时资源，允许按生命周期复用显存。加上 `--persistent` 可保留两者的存储；两种模式都会在顶点变化后重新构建加速结构。

`--materials` 让两个 TLAS 实例共享同一个 BLAS，以 `instance_shader_binding_table_record_offset` 选择不同的 Closest Hit 着色器。`--indirect` 额外要求 `TRACE_RAYS_INDIRECT`。图内将发射尺寸复制到临时缓冲区，使用 `.reads(hatsune::TaskStages::INDIRECT_COMMAND_READ, dimensions)` 声明依赖。两项与 `--graph` 合用时，读回 `[39, 23, 7]`，回放后为 `[7, 39, 23]`。这两个选项都只用于光追管线，不能与 `--query` 合用。

`PipelineManager` 热重载成功后，原来的 SBT 不能用于新管线。`create_default_sbt()` 生成的表带有管线标识，直接和间接发射都会检查。可在帧边界更新表，示例见[热重载回归](tests/ray_tracing_reload/main.cpp)：

```cpp
if (!pipeline->is_sbt_current(sbt.table)) {
    auto old = sbt.buffer;
    sbt = pipeline->create_default_sbt();
    device.destroy_buffer(old); // 旧表的最后一次使用已经提交
}
```

如果图中注册了 SBT，还要替换图的外部缓冲区并在录制时使用新表。自定义 SBT 的 `source_pipeline_id` 默认为零，兼容性由调用者负责。

光追始终是核心 API 的一部分，不需要打开编译选项。示例分别通过 `Instance::try_choose_device()` 请求 `RAY_TRACING_PIPELINE` 或 `RAY_QUERY`，不要求两者同时存在。找不到满足条件的设备时返回 `77`，CTest 将对应测试标为跳过。

### 按测试对象运行回归

根目录的 [tests/](tests/) 只验证 Hatsune 本身。直接运行示例或依赖示例实现的测试放在 `examples/<示例名>/tests/`，由示例自己的 CMake 注册并标记为 `example`。例如，[光追命令行用例](examples/ray_tracing/tests/)跟随示例，[管线热重载与 SBT 校验](tests/ray_tracing_reload/)使用独立着色器，属于框架测试。

```sh
ctest --preset hatsune -LE example  # 只运行 Hatsune 框架测试
ctest --preset hatsune -L example   # 只运行示例测试
ctest --preset hatsune -LE gpu  # SBT 和代码生成的 CPU 测试
ctest --preset hatsune -L offline -V  # 不加载运行时 Slang 编译器
ctest --preset hatsune -L rt -V # 显式命令与 TaskGraph 光追回归
ctest --preset hatsune -L mesh -V # Mesh/Task 直接、间接和带计数的间接绘制
ctest --preset hatsune -L wsi -V # 当前平台的呈现与窗口尺寸变化
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_LAYER_VALIDATE_SYNC=1 ctest --preset hatsune -V
```

最后一条命令需要安装 Vulkan 验证层。GPU 测试也会检查输出中的 `VUID-` 和 `SYNC-HAZARD`，避免只看进程退出码而漏掉验证错误。

### 查询窗口呈现能力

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

[X11](tests/swapchain_x11)、[原生 Wayland](tests/swapchain_wayland) 和 [Win32](tests/swapchain_win32) 共用[六帧呈现测试](tests/swapchain_present.hpp)，第 4 帧调整窗口大小。Wayland 测试需要 `wayland-client` 和带 Wayland 支持的 GLFW 3.4+，不会回退到 XWayland。只有实时示例的窗口模式和 Wayland 测试使用 GLFW，核心库不依赖它。Linux 两条路径已实测，Win32 尚待 Windows 环境编译和实测。

### TaskGraph 提交与外部同步

`graph.submit()` 结束当前分段，下一段的所有队列都会等待上一段。需要呈现时，在最后一次使用交换链图像的分段后调用 `graph.present()`（默认主队列），然后用 `graph.complete()` 编译。图接管交换链的获取等待与呈现信号，不接收额外命令列表或外部信号量指针。

手动命令和外部信号量用 `device.submit_commands()` 提交。通过**同一设备上已经提交**的队列序号连接图，两端都不需要 CPU 等待：

```cpp
auto const index = device.submit_commands({.queue = queue, .command_lists = commands});
auto const execution = graph.execute(std::array{std::pair{queue, index}});
device.submit_commands({
    .signal_timeline_semaphores = std::array{std::pair{done, hatsune::u64{1}}},
    .wait_queue_submit_indices = execution.submissions.span(),
});
```

传给 `execute()` 的依赖仅用于本次回放的第一段，按队列取最大值并与图推导出的等待合并，也可以传入另一张图的 `execution.submissions.span()`。调用者仍需声明正确的资源访问和图外图像布局。见[跨队列回归](tests/task_graph_submission/main.cpp)。

### 等待一张图完成

`TaskGraph::execute()` 异步提交，返回 `TaskGraphExecution`，记录本次执行在每条使用过的队列上的最后一个提交序号。CPU 读回前既要在图中声明 `.reads(hatsune::TaskStages::HOST, ...)`，也要等待提交完成。无需等待整个设备空闲。

```cpp
auto const execution = graph.execute();
execution.wait(device);
```

图执行后会自动标记 `ti.allocator` 的上传批次。自行使用 `RingBuffer` 时，应在最后一个消费者提交后调用 `reuse_memory_after_pending_submits()`；只有标记时所有队列的提交都完成后才能复用该批空间。`allocate()` 不阻塞，空间不足时返回 `std::nullopt`，不会覆盖未标记或仍在使用的数据。

手动提交使用 `vkQueueSubmit2`，`CommandSubmitInfo` 的数组字段都是 `std::span`，只需在 `submit_commands()` 调用期间有效。`device.wait_on_submit({.queue = queue, .queue_submit_index = index, .timeout = 0})` 可以非阻塞地查询进度：已完成返回 `true`，超时返回 `false`。省略 `timeout` 时等待完成。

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

`HATSUNE_BUILD_OFFLINE` 控制示例和测试的离线版本，默认跟随首次配置的 `HATSUNE_BUILD_SHADER_MANAGER`。关闭运行时编译并单独开启离线版本时，可运行光追示例和提供离线变体的框架测试，不构建实时渲染示例。离线光追程序名为 `hatsune_ray_tracing_offline`，命令行参数与运行时版本相同。

```sh
cmake -S . -B build/offline -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DHATSUNE_BUILD_SHADER_MANAGER=OFF -DHATSUNE_BUILD_OFFLINE=ON
cmake --build build/offline -j3
ctest --test-dir build/offline -L offline --output-on-failure
```

仅构建核心库及其测试时无需 Slang 或 Python：

```sh
cmake -S . -B build/core-only -G Ninja \
  -DHATSUNE_BUILD_SHADER_MANAGER=OFF -DHATSUNE_BUILD_TASK_GRAPH=OFF \
  -DHATSUNE_BUILD_OFFLINE=OFF -DHATSUNE_BUILD_EXAMPLES=OFF -DHATSUNE_BUILD_TESTS=ON
cmake --build build/core-only -j3
ctest --test-dir build/core-only --output-on-failure
```

## 从代码开始

- [Slang + TaskGraph](tests/slang_task_graph/main.cpp)：覆盖设备地址、Bindless `BufferId`、存储图像 `ImageViewId`，同时测试运行时编译和离线 SPIR-V。GPU 写入并复制 64 个整数，CPU 逐项检查 `3 * i + 39`。
- [Slang 诊断](tests/slang_diagnostics/main.cpp)：拒绝错误扩展名、缺失源码、缺失入口和不匹配的着色器阶段，随后继续编译有效入口。
- [SBT 布局](tests/sbt_layout/main.cpp)：乱序着色器组、多个 RayGen、空区域和记录偏移边界，不依赖 GPU。
