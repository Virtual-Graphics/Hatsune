# Hatsune 测试

先在仓库根目录[配置并构建](../docs/build.md)。以下命令使用 Debug 预设。

## 按测试对象运行回归

根目录的 [tests/](./) 只验证 Hatsune 本身。直接运行示例或依赖示例实现的测试放在 `examples/xx_example_name/tests/`，由示例自己的 CMake 注册并标记为 `example`。例如，[光追命令行用例](../examples/09_ray_tracing/tests/)跟随示例，[管线热重载与 SBT 校验](ray_tracing_reload/)使用独立着色器，属于框架测试。

```sh
ctest --preset hatsune -LE example  # 只运行 Hatsune 框架测试
ctest --preset hatsune -L example   # 只运行示例测试
ctest --preset hatsune -LE gpu  # 内存分配、SBT 和代码生成的 CPU 测试
ctest --preset hatsune -L offline -V  # 不加载运行时 Slang 编译器
ctest --preset hatsune -L rt -V # 显式命令与 TaskGraph 光追回归
ctest --preset hatsune -L mesh -V # Mesh/Task 绘制与地形网格簇剔除对照
ctest --preset hatsune -L task_graph -V # 图调度、回放和相关示例
ctest --preset hatsune -L wsi -V # 当前平台的呈现与窗口尺寸变化
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_LAYER_VALIDATE_SYNC=1 ctest --preset hatsune -V
```

最后一条命令需要安装 Vulkan 验证层。GPU 测试也会检查输出中的 `VUID-` 和 `SYNC-HAZARD`，避免只看进程退出码而漏掉验证错误。

设备或窗口系统不满足测试条件时，GPU 测试可以返回 `77`，CTest 将其标为跳过。窗口测试共享 `hatsune_display` 资源锁，避免并行调整窗口大小互相干扰。

## 代表性框架回归

- [Slang + TaskGraph](slang_task_graph/main.cpp)：覆盖设备地址、Bindless `BufferId`、存储图像 `ImageViewId`，同时测试运行时编译和离线 SPIR-V。GPU 写入并复制 64 个整数，CPU 逐项检查 `3 * i + 39`。
- [Slang 诊断](slang_diagnostics/main.cpp)：拒绝错误扩展名、缺失源码、缺失入口和不匹配的着色器阶段，随后继续编译有效入口。
- [SBT 布局](sbt_layout/main.cpp)：乱序着色器组、多个 RayGen、空区域和记录偏移边界，不依赖 GPU。
- [CPU 内存池](memory_arena/main.cpp)：验证名称与类型化记录混合分配、非对齐外部缓冲区、扩容和清空复用；[TaskGraph 回放](task_graph_replay/main.cpp) 还会用很小的初始内存池强制扩容。
- [上传内存](ring_buffer/main.cpp)：通过时间线信号量分批放行 GPU 提交，验证回绕和回收行为。
- [队列提交](task_graph_submission/main.cpp)：手动提交、图执行和后续 GPU 提交之间的依赖。
- [Slang 热重载](slang_reload/main.cpp)：不兼容的参数布局或工作组变更不能替换有效管线。

## 独立工程回归

[consumer](consumer/) 是单独配置的 CMake 工程，不在默认测试中嵌套构建第二份 Hatsune。它从应用子目录调用 `hatsune_compile_shader`，使用自定义宏和 include 路径，通过离线 SPIR-V 和运行时 Slang 分别向 Bindless 缓冲区写入 `39` 并读回。仅 Core 模式只跑离线路径。

从仓库根目录执行，安装包测试以已构建的 `release` 预设为例：

```sh
cmake -S tests/consumer -B build/use-subdir -G Ninja -DHATSUNE_SOURCE_DIR="$PWD"
cmake -S tests/consumer -B build/use-fetch -G Ninja -DHATSUNE_SOURCE_DIR="$PWD" -DUSE_FETCHCONTENT=ON
cmake --install build/release --prefix "$PWD/build/sdk"
cmake -S tests/consumer -B build/use-package -G Ninja -DCMAKE_PREFIX_PATH="$PWD/build/sdk" -DCMAKE_BUILD_TYPE=Release
cmake -S tests/consumer -B build/use-core -G Ninja -DCMAKE_PREFIX_PATH="$PWD/build/sdk" -DCMAKE_BUILD_TYPE=Release -DCORE_ONLY=ON
for mode in subdir fetch package core; do
    cmake --build "build/use-$mode" -j3 && ctest --test-dir "build/use-$mode" --output-on-failure || exit 1
done
```
