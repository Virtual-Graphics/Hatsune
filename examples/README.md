# Hatsune 示例

下面的目标由 `HATSUNE_BUILD_EXAMPLES=ON` 启用。默认预设在仓库根目录运行，见[构建指南](../docs/build.md)。

| 构建目标 | 输出 | TaskGraph | 运行时 Slang | 额外要求 |
| --- | --- | --- | --- | --- |
| [`hatsune_realtime_renderer`](realtime_renderer/README.md) | 交互窗口或 PPM 图像 | 需要 | 需要 | 仅窗口模式需要 GLFW 3.4+ |
| [`hatsune_ray_tracing`](ray_tracing/README.md) | 终端中的射线命中结果 | 可选 | 需要 | Ray Tracing Pipeline 或 Ray Query |
| [`hatsune_ray_tracing_offline`](ray_tracing/README.md) | 同上，使用内嵌 SPIR-V | 可选 | 不需要 | 同上，构建时启用 `HATSUNE_BUILD_OFFLINE` |

## 按问题找代码

- **不用 TaskGraph 怎么上传网格和纹理？** [Orrery 的场景初始化](realtime_renderer/scene.cpp)把两类数据合并到一次上传中，手动录制复制、屏障和延迟销毁。
- **图负责什么，渲染器负责什么？** 对比 [Forward 和 Sky 的访问声明与绘制命令](realtime_renderer/renderer.cpp)，再看[窗口循环](realtime_renderer/window.cpp)如何选择帧槽、获取图像和处理尺寸变化。
- **如何比较手动同步与图调度？** 对照光追示例的[显式命令](ray_tracing/main.cpp)与[图版本](ray_tracing/graph.cpp)。两条路径使用[同一份 Slang 着色器](ray_tracing/triangle.slang)，可直接比较首次发射的结果。

## 新增示例时

每个示例使用独立目录、`CMakeLists.txt` 和 `README.md`，说明所需设备能力、运行命令和可观察的结果。在[示例入口](CMakeLists.txt)按所需模块注册目标，不要求所有示例都使用 TaskGraph、运行时 Slang 或窗口系统。

依赖示例代码的测试放在对应的 `tests/` 子目录，仅在 `HATSUNE_BUILD_TESTS` 开启时注册并添加 `example` 标签。独立验证框架行为的测试放在[根目录的 tests/](../tests/README.md)。
