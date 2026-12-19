# 从 Daxa 到 Hatsune：迁移记录

Hatsune 基于 [Daxa](../UPSTREAM.md) 演进。构建方法和示例见 [README](../README.md)。这里按开发阶段记录设计决定和回归结果。当前接口与用法以使用指南和源码为准。

## 1. 已跑通：固定行为基线

- C++23 公共 API、Slang 单一编译前端，核心库不依赖运行时编译器。示例与测试按目录拆分 CMake。
- Vulkan 1.4 设备筛选。加速结构、Ray Query、Ray Tracing Pipeline、间接发射按设备能力选择，不用构建开关划分不同版本的库。
- TaskGraph 计算、复制和读回，分别覆盖 GPU 地址与 Bindless `BufferId`。
- 使用显式命令构建 BLAS、TLAS，在同一份 Slang 场景验证管线和查询。默认 SBT 按 RayGen、Miss、Hit、Callable 分区，同类组维持声明顺序。偏移以记录为单位，每次发射只选一个 RayGen。

## 2. 已跑通：TaskGraph 光追依赖

- 图内创建 BLAS 和 TLAS，使用图的内存块分配存储。临时资源参与显存复用，持久化加速结构由构建任务初始化，不执行缓冲区清零。
- [光追图](../examples/09_ray_tracing/graph.cpp) 声明两次构建、共享 scratch、BLAS/TLAS 遍历、SBT 读取、复制与主机读取的依赖。显式命令版仍作为对照。TraceRays 与 Compute Ray Query 都验证了替换顶点缓冲区后的图回放。
- `execute()` 返回各队列实际提交的序号，可供 CPU 等待或传给后续 GPU 提交。[跨队列测试](../tests/task_graph_submission/main.cpp) 在销毁图之后等待并读回数据，不依赖 Slang 编译器和光追硬件。

## 3. 已跑通：统一资源与参数模型

资源堆按设备报告的描述符大小、对齐和保留区分配，采样器使用独立的堆。SPIR-V 的 set/binding 装饰映射到存储缓冲区、存储图像、采样图像、采样器、设备地址表和 TLAS。命令通过 `push_data()` 写入参数。旧的描述符集、管线布局和 Push Constants 命令路径已移除。

## 4. 已跑通：分离着色器执行方式

Graphics 与 Compute 使用 Shader Object；Ray Tracing 保留专用 `VkPipeline`、着色器组与 SBT。两条路径共享资源堆和 Push Data。[离屏回归](../tests/shader_objects/main.cpp) 覆盖 Vertex、Fragment、Compute 三个阶段和小容量堆；独立光追与图回放测试覆盖 TraceRays 和 Compute Ray Query。多实例光追覆盖两个材质命中组、间接发射及图回放。默认 SBT 记录来源管线，热重载测试覆盖编译失败保留旧表和成功后重建新表。Mesh/Task 的 GPU 回归见第 8 节，曲面细分仍待测。

## 5. 已跑通：Slang 反射与离线着色器

- `hatsune_compile_shader` 调用 `slangc`，用反射 JSON 生成 C++ 参数、布局断言、堆绑定和线程组元数据，提供可选的内嵌 SPIR-V 头。示例和测试不再手写图形与光追的 `Params`。
- 运行时 `PipelineManager` 校验阶段和 Push Data 所需范围，缓存键包含声明大小。离线版本直接使用核心 API，不链接 Slang；两种模式共用绘制、TraceRays、Ray Query 和图回放逻辑。

## 6. 已跑通：嵌套参数、重载校验与 TaskGraph 字段绑定

- [布局回归](../tests/slang_layout)用非方阵覆盖显式行主序、列主序、矩阵数组、二维数组以及含 `BufferId` 和尾部填充的结构体数组。运行时与离线共用生成的 C++ 类型，GPU 读回 `[11, 17, 23, 39, 46]`。反射大小 156 字节，C++ 对齐后为 160 字节。不能用自然 C++ 布局表示的字段组合会报错。
- [热重载回归](../tests/slang_reload)覆盖首次编译失败后恢复、同尺寸字段及矩阵变更、缓存命中、并行阶段编译和部分管线更新。缓存保存各入口的布局描述，格式变更时重新编译，不迁移旧缓存。同一次运行中，布局变化时保留正在使用的管线，[光追回归](../tests/ray_tracing_reload)也检查旧 SBT 是否仍能发射。
- `TaskInterface::bind` 将图资源写入生成的字段。计算任务和光追图均不需要共享 `.inl`，读写依赖仍显式声明。支持缓冲区地址、`BufferId`、`ImageViewId` 和 `TlasId`。

## 7. 原生 C++ 任务与后端清理

- 已删除 Task Head 宏、共享 `.inl` 和附件参数打包器。图只负责声明依赖、解析资源和安排同步，Slang 生成的参数类型决定字段布局。
- `Task` 通过 `.reads(TaskStages::HOST, buffer)` 等显式指定阶段，未选队列时使用图的 `default_queue`。回调按 C++ 对象生命周期管理，支持只移动捕获。[图回放测试](../tests/task_graph_replay)覆盖重复执行、外部图像替换、逐 mip 视图和捕获释放。
- 计算、光栅、光追与光追库直接读取原生 C++ 管线描述，光追阶段和组使用 `std::span`。管线保留元数据，不保留外部 SPIR-V 指针。录制器在绑定时保存管线类型、Push Data 范围和 SBT 来源，不再借用管线指针做后续校验。
- 实例和设备创建、特性筛选、属性查询统一使用 C++ 描述。Vulkan 属性逐字段转换，扩展属性使用 `std::optional`，不再假设两边内存布局相同。[设备测试](../tests/device_properties)检查特性标志、可选属性、队列数和设备选择结果。
- 公共 C++ 和 Slang 头已移除 Daxa 兼容宏，句柄直接持有各自的实现指针。引用计数由所属模块实例化。[句柄测试](../tests/managed_handles)覆盖单一持有者的自赋值、复制和移动，以及提交后释放命令列表和信号量。
- 设备初始化和日常提交统一走 `vkQueueSubmit2`。命令列表、信号量和跨队列等待直接读取 `std::span`，不再依赖句柄或 `std::pair` 的内存布局。提交前检查设备归属与资源 ID，包括 BLAS 和 TLAS。[句柄测试](../tests/managed_handles)还覆盖零超时轮询、延迟销毁和一次提交 256 个时间线信号量。
- 交换链、表面查询与二进制、时间线信号量使用原生 C++，已移除 `src/backend/swapchain.h`。`Device::query_surface()` 返回 `std::optional<SurfaceInfo>`，保留格式与色彩空间的配对；时间线信号统一使用 `signal_value()`。[X11 回归](../tests/swapchain_x11)检查 FIFO、窗口尺寸变化、帧时间线和呈现 ID。

## 8. 原生 C++ 后端、Slang 布局校验与平台回归

- 已删除 `src/backend/` 私有 C 镜像和 `src/cpp_wrapper.cpp` 转发层。资源池、命令录制、事件、时间戳查询池和内存块直接使用 C++ 描述。BLAS/TLAS 的尺寸查询与构建命令共用同一套 Vulkan 参数转换，三角形与 AABB 通过 `std::variant` 区分。
- `Device::device_memory_report()` 一次返回资源列表和内存块句柄。[句柄测试](../tests/managed_handles)从内存块创建缓冲区，检查地址反查、引用计数和显存报告，并验证事件同步、时间戳可用性和 GPU 读回。
- 生成的 `push_layout` 可通过 `expected_push_layout` 交给运行时编译器。首次编译、缓存命中和热重载均可对照宿主布局。[布局测试](../tests/slang_layout)覆盖大小不变的矩阵主序变化，以及缓存命中时 `BufferId` 与 `SamplerId` 的类型冲突。旧缓存直接失效；运行中的管线与 SBT 仍受保护。
- [呈现回归](../tests/swapchain_present.hpp)在第 4 帧调整窗口尺寸，检查 6 帧 FIFO 呈现的图像尺寸、时间线和呈现 ID。[X11](../tests/swapchain_x11) 和[原生 Wayland](../tests/swapchain_wayland) 已在 AMD RENOIR 与 RTX 3060 Laptop 上实测。Wayland 的 `resize()` 接受帧缓冲像素尺寸；[Win32](../tests/swapchain_win32) 已接入同一测试，尚未在 Windows 上验证。
- [Mesh/Task 回归](../tests/mesh_shader)在 RTX 3060 Laptop 上分别使用运行时 Slang 和离线 SPIR-V 执行直接、间接和带计数的间接绘制，均读回 `[39, 46, 39]`。设备筛选与创建现在都要求 `drawIndirectCount`，Mesh/Task 仍按硬件能力选择。

## 9. 用实时渲染器验证框架边界

- [Orrery](../examples/07_realtime_renderer/)把场景、相机、帧槽和窗口循环留在示例。一次性模型和纹理上传直接录制命令，每帧的姿态上传、前向绘制、天空、色调映射和呈现或读回使用 [TaskGraph](../examples/07_realtime_renderer/renderer.cpp)。两条路径可以共存，不要求应用采用统一帧管理器。
- 图声明颜色与深度附件的读写，回调决定何时开始和结束动态渲染。前向绘制清除两个附件，天空加载它们，只覆盖深度仍为远平面的像素。`ti.bind()` 把图资源写入 Slang 生成的参数，采样器、相机和曝光由示例填写。没有新增渲染 DSL 或扩展框架 API。
- [窗口循环](../examples/07_realtime_renderer/window.cpp)在重用帧槽前等待该槽上次提交，获取图像后用 `set_image()` 替换外部目标，调整尺寸时释放旧图并重建交换链。两个帧槽独立于交换链图像索引。已在 AMD RENOIR 和 RTX 3060 Laptop 上验证原生 Wayland 与 X11 的连续呈现和尺寸变化。
- [示例回归](../examples/07_realtime_renderer/tests/)使用 383×217 的离屏目标验证边缘工作组、非零 `first_vertex` 的晶体、背景、动画和曝光回放。窗口测试在第 5 帧后改变尺寸，第 12 帧后检查时间线。它们与[光追示例回归](../examples/09_ray_tracing/tests/)都由对应示例注册，根目录 [tests/](../tests/) 只保留框架测试。

## 10. 上传内存、提交与计算入口契约

- [RingBuffer](../tests/ring_buffer) 按批次记录每条队列的提交序号。空间不足时非阻塞查询，只回收已标记且已完成的批次。测试覆盖刚好占满、回绕、对齐填充、移动所有权和被时间线信号量阻塞的两批提交。
- `submit()` 只划分提交段，`present(queue)` 选择呈现队列，`complete()` 编译图；已移除未生效的附加命令、信号量和执行选项。`execute(waits)` 接收本次回放的外部队列依赖，返回的序号可以继续传给图或手动提交。见[提交回归](../tests/task_graph_submission)和[回放回归](../tests/task_graph_replay)。
- [Slang 运行时](../src/utils/impl_pipeline_manager.cpp)按入口反射计算工作组大小，缓存格式 v5 同时保存三个维度与 Push Data 布局。`expected_thread_group_size` 可对照生成的 C++ 元数据验证首次编译和缓存命中。未设置预期值时，[串行与并行热重载](../tests/slang_reload)仍拒绝改变正在使用的管线的工作组大小。

### 后续工作

- 在 Windows 上编译并运行 Win32 交换链回归，检查窗口缩放与呈现同步。
- 补齐曲面细分控制和求值阶段的 Shader Object 离屏绘制与 GPU 读回。
