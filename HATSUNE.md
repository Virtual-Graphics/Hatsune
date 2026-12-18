# Hatsune 迁移路线

Hatsune 基于 [Daxa](UPSTREAM.md) 演进。构建方法和示例见 [README](README.md)。下面区分已能运行的基线与尚未完成的设计目标。

## 1. 已跑通：固定行为基线

- C++23 公共 API、Slang 单一编译前端，核心库不依赖运行时编译器。示例与测试按目录拆分 CMake。
- Vulkan 1.4 设备筛选。加速结构、Ray Query、Ray Tracing Pipeline、间接发射按设备能力选择，不用构建开关划分不同版本的库。
- TaskGraph 计算、复制和读回，分别覆盖 GPU 地址与 Bindless `BufferId`。
- 使用显式命令构建 BLAS、TLAS，在同一份 Slang 场景验证管线和查询。默认 SBT 按 RayGen、Miss、Hit、Callable 分区，同类组维持声明顺序。偏移以记录为单位，每次发射只选一个 RayGen。

## 2. 已跑通：TaskGraph 光追依赖

- 图内创建 BLAS 和 TLAS，使用图的内存块分配存储。临时资源参与显存复用，持久化加速结构由构建任务初始化，不执行缓冲区清零。
- [光追图](examples/ray_tracing/graph.cpp) 声明两次构建、共享 scratch、BLAS/TLAS 遍历、SBT 读取、复制与主机读取的依赖。显式命令版仍作为对照。TraceRays 与 Compute Ray Query 都验证了替换顶点缓冲区后的图回放。
- `execute()` 返回各队列实际提交的序号，可供 CPU 等待或传给后续 GPU 提交。[跨队列测试](tests/task_graph_submission/main.cpp) 在销毁图之后等待并读回数据，不依赖 Slang 编译器和光追硬件。

## 3. 已跑通：统一资源与参数模型

资源堆按设备报告的描述符大小、对齐和保留区分配，采样器使用独立的堆。SPIR-V 的 set/binding 装饰映射到存储缓冲区、存储图像、采样图像、采样器、设备地址表和 TLAS。命令通过 `push_data()` 写入参数。旧的描述符集、管线布局和 Push Constants 命令路径已移除。

## 4. 已跑通：分离着色器执行方式

Graphics 与 Compute 使用 Shader Object；Ray Tracing 保留专用 `VkPipeline`、着色器组与 SBT。两条路径共享资源堆和 Push Data。[离屏回归](tests/shader_objects/main.cpp) 覆盖 Vertex、Fragment、Compute 三个阶段和小容量堆；独立光追与图回放测试覆盖 TraceRays 和 Compute Ray Query。Mesh、曲面细分尚未做 GPU 回归。后续补充多材质命中组、间接发射与管线热重载后的 SBT 重建测试。

## 5. Slang 成为布局的唯一来源

现有反射检查入口名和阶段，尚未生成宿主类型。下一阶段由 Slang Reflection 生成 C++ 参数、布局断言和资源元数据，逐步淘汰共享 `.inl` 宏。区分开发期运行时编译、热重载和发布期离线产物，并校验两种模式的布局与结果一致。
