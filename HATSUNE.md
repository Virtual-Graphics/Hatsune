# Hatsune 迁移路线

Hatsune 基于 [Daxa](UPSTREAM.md) 演进。构建方法和示例见 [README](README.md)。下面区分已能运行的基线与尚未完成的设计目标。

## 1. 已跑通：固定行为基线

- C++23 公共 API、Slang 单一编译前端，核心库不依赖运行时编译器。示例与测试按目录拆分 CMake。
- Vulkan 1.4 设备筛选。加速结构、Ray Query、Ray Tracing Pipeline、间接发射按设备能力选择，不用构建开关划分不同版本的库。
- TaskGraph 计算、复制和读回，分别覆盖 GPU 地址与 Bindless `BufferId`。
- 使用显式命令构建 BLAS、TLAS，在同一份 Slang 场景验证管线和查询。默认 SBT 按 RayGen、Miss、Hit、Callable 分区，同类组维持声明顺序。偏移以记录为单位，每次发射只选一个 RayGen。

## 2. 下一步：让 TaskGraph 负责光追依赖

把示例中的两次构建、共享 scratch 的写后写依赖、TLAS 读取、SBT 读取和结果回传声明成图任务。保留显式命令版本作对照。验收条件是两条光追路径结果一致、同步验证无报错、无 RT 设备仍可执行普通计算图。

继续移除 `src/backend/` 里镜像 C++ 结构的旧声明和强制转换，让核心内部直接传递 C++ 描述。以提交序号和队列完成状态管理资源生命周期，不让引擎的帧循环成为核心的前提。

## 3. 统一资源与参数模型

保留资源 ID、Buffer Device Address、动态渲染、Synchronization2 和时间线信号量。将目前的全局描述符集与 Push Constants 迁移到 Descriptor Heap 与 Push Data。先验证缓冲区、图像和采样器，再验证同一个 TLAS 能被 Compute Ray Query 与 RT Pipeline 访问。迁移期间持续运行现有回归。

## 4. 分离着色器执行方式

Graphics 和 Compute 迁移到 Shader Object；Ray Tracing 保留专用 `VkPipeline`、着色器组与 SBT。两条执行路径共用上一步的资源和参数布局，不要求光追模拟 Shader Object。补充光栅离屏读回、多材质命中组、间接发射与管线热重载后的 SBT 重建测试。

## 5. Slang 成为布局的唯一来源

现有反射检查入口名和阶段，尚未生成宿主类型。下一阶段由 Slang Reflection 生成 C++ 参数、布局断言和资源元数据，逐步淘汰共享 `.inl` 宏。区分开发期运行时编译、热重载和发布期离线产物，并校验两种模式的布局与结果一致。
