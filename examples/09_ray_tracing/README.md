# 09 · 三角形光追 · TraceRays 与 Ray Query

无需窗口。同一份场景可以用两种方式发射射线，也可以对照[显式命令](main.cpp)和 [TaskGraph](graph.cpp) 是怎样组织相同工作的。

光追始终是核心 API 的一部分，不需要打开编译选项。示例分别通过 `Instance::try_choose_device()` 请求 `RAY_TRACING_PIPELINE` 或 `RAY_QUERY`，不要求两者同时存在。找不到满足条件的设备时返回 `77`，CTest 将对应测试标为跳过。

## 运行

在仓库根目录执行。默认使用运行时 Slang；[离线构建](../../docs/build.md)请改用 `hatsune_ray_tracing_offline`。`--graph` 需要 `HATSUNE_BUILD_TASK_GRAPH=ON`。

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_ray_tracing
rt=./build/hatsune/examples/09_ray_tracing/hatsune_ray_tracing
"$rt"                   # 显式命令 + TraceRays
"$rt" --query           # 显式命令 + Compute Ray Query
"$rt" --graph           # TaskGraph + TraceRays
"$rt" --graph --query   # TaskGraph + Compute Ray Query
"$rt" --materials       # 两个实例使用不同的 Hit Group
"$rt" --graph --materials --indirect  # 图内复制发射参数，间接发射三条射线
```

[示例](main.cpp) 构建一个三角形的 BLAS 和含一个实例的 TLAS。[同一份 Slang 源码](triangle.slang) 通过 `hatsune::TlasId` 访问场景，通过设备地址写回结果。两条射线分别穿过三角形中心和外侧，预期输出：

```text
TraceRays: hit=39 miss=7
RayQuery: hit=39 miss=7
```

## 图回放与资源依赖

[TaskGraph 版本](graph.cpp) 用两个 `AccelerationStructureBuildTask` 分别构建 BLAS 和 TLAS。两者都声明 `.reads_writes(scratch)`，由图安排同一块 scratch 的复用。随后图调度光追、复制和主机读取，不需要手写屏障。管线任务还声明读取 SBT。**遍历 TLAS 的任务必须同时声明读取它引用的 BLAS**：图无法从实例中的 GPU 地址推断依赖，遗漏后可能提前复用 BLAS 所占的显存。

`--graph` 只编译一次图。首次执行后，示例用 `set_buffer()` 换入向右平移的三角形顶点，再次执行并验证读回值从 `[39, 7]` 变为 `[7, 39]`。默认 BLAS/TLAS 是临时资源，允许按生命周期复用显存。加上 `--persistent` 可保留两者的存储；两种模式都会在顶点变化后重新构建加速结构。

`--materials` 让两个 TLAS 实例共享同一个 BLAS，以 `instance_shader_binding_table_record_offset` 选择不同的 Closest Hit 着色器。`--indirect` 额外要求 `TRACE_RAYS_INDIRECT`。图内将发射尺寸复制到临时缓冲区，使用 `.reads(hatsune::TaskStages::INDIRECT_COMMAND_READ, dimensions)` 声明依赖。两项与 `--graph` 合用时，读回 `[39, 23, 7]`，回放后为 `[7, 39, 23]`。这两个选项都只用于光追管线，不能与 `--query` 合用。

## 热重载与 SBT

`PipelineManager` 热重载成功后，原来的 SBT 不能用于新管线。`create_default_sbt()` 生成的表带有管线标识，直接和间接发射都会检查。可在帧边界更新表，示例见[热重载回归](../../tests/ray_tracing_reload/main.cpp)：

```cpp
if (!pipeline->is_sbt_current(sbt.table)) {
    auto old = sbt.buffer;
    sbt = pipeline->create_default_sbt();
    device.destroy_buffer(old); // 旧表的最后一次使用已经提交
}
```

如果图中注册了 SBT，还要替换图的外部缓冲区并在录制时使用新表。自定义 SBT 的 `source_pipeline_id` 默认为零，兼容性由调用者负责。

## 验证

```sh
cmake --build --preset hatsune
ctest --preset hatsune -L '^example$' -L '^rt$' -V
```

[示例用例](tests/CMakeLists.txt)按已构建的目标注册，覆盖运行时与离线版本、显式与图执行、材质和间接发射。

[学习路线](../README.md)
