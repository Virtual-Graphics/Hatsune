# Upstream provenance / 上游来源

**Hatsune is an independent, modified fork of [Daxa](https://github.com/Ipotrick/Daxa), not an official release of Daxa.**

- Original project: Daxa, by Patrick Ahrens (Ipotrick) and contributors.
- Upstream repository: `https://github.com/Ipotrick/Daxa.git` (Git remote `upstream`).
- Fork point: [`fbfb358c7b416aeb33769a29e4a8dc1bdebb20d6`](https://github.com/Ipotrick/Daxa/commit/fbfb358c7b416aeb33769a29e4a8dc1bdebb20d6).
- Original copyright: Copyright (c) 2021 Ipotrick (Patrick Ahrens).
- License: [MIT](LICENSE). The original copyright and permission notice are retained.

Hatsune 直接修改 Daxa 的实现，保留上游 Git 历史。资源 ID、Bindless 表、命令记录、提交与资源回收、TaskGraph、管线管理器和光追支持都源自上游。Hatsune 的项目名、接口变更和后续技术路线不代表上游维护者的决定。

## 与分叉点的主要区别

- 改为 C++23、`hatsune::` 命名空间和 `hatsune::core` 等模块化构建目标，公共头文件位于 `include/hatsune/`。删除公共 Daxa 宏和 C 句柄声明，不提供兼容 Daxa 的 C ABI。
- 只保留 Slang 前端，拆开核心运行库与运行时着色器编译器。移除旧的 C、GLSL 等示例及未迁移的 ImGui、资源查看器和 FSR2 集成；其原始实现仍可在上游提交中查阅。
- 以 Vulkan 1.4 为基线，分开检测加速结构、Ray Query、Ray Tracing Pipeline 与间接发射能力。调整默认 SBT 的分组、对齐和多 RayGen 存储，检查热重载后的 SBT 来源，新增 CPU 与真实 GPU 回归。
- 使用 `VK_EXT_descriptor_heap` 与 Push Data，图形和计算切换到 `VK_EXT_shader_object`；光追管线与 Shader Object 共用描述符堆映射。
- 增加构建期 Slang 反射生成 C++ 参数布局、资源元数据和内嵌 SPIR-V，离线示例不依赖 Slang 运行库。首次编译、缓存命中和热重载可按阶段核对生成的参数布局，TaskGraph 可以直接绑定生成的参数字段。
- 扩展 TaskGraph，使图可以分配 BLAS，显式声明加速结构构建任务，并返回每次执行的队列提交序号。
- 使用 `vkQueueSubmit2` 和原生 C++ 提交描述。重写表面查询、交换链和信号量接口，移除 Linux 强制立即呈现的代码。
- 移除 `src/backend/` 中的私有 C 镜像和 `src/cpp_wrapper.cpp` 转发层。资源存储、命令录制、同步与加速结构构建直接使用 C++ 描述，不再维护第二套 C 接口。

重写接口和删除转发层不改变代码的上游来源。追溯某个文件时，可使用 `git log --follow -- <path>` 或 `git show fbfb358c:<upstream-path>`。
