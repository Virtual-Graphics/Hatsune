# 04 · TaskGraph：同一个 Bloom，三种执行方式

![两次计算调度为霓虹星环叠加光晕](preview.webp)

[main.cpp](main.cpp) 生成一幅霓虹星环。两次 [Slang 调度](bloom.slang)分离亮部并做水平滤波，再做垂直滤波并叠加原图。三条路径使用完全相同的像素和管线，没有窗口、示例运行框架或外部素材。

在仓库根目录使用[默认预设](../../docs/build.md)：

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_task_graph_bloom
bloom=./build/hatsune/examples/04_task_graph/hatsune_task_graph_bloom
"$bloom" --manual build/manual.ppm
"$bloom" --graph  build/graph.ppm
"$bloom" --mixed  build/mixed.ppm
ctest --preset hatsune -R '^task_graph_bloom$' -V
```

| 路径 | 谁录制上传与读回 | 谁管理中间缓冲区与同步 |
| --- | --- | --- |
| [手动](manual.cpp) | 调用者 | 逐个创建 Buffer，显式插入复制、计算、主机读取屏障 |
| [图](task_graph.cpp) | 图中的复制与 Host 任务 | 图管理源图、水平滤波结果、输出三个临时 Buffer |
| [混合](task_graph.cpp) | 图外的两次手动提交 | 只把两个计算任务交给图；源和输出由调用者管理 |

建议先对照 `manual()` 与 `add_bloom()`：`.reads()`、`.writes()` 声明依赖，`ti.bind()` 只把本次执行的地址写入 Slang 参数。管线、Push Data 和 Dispatch 仍由回调决定。

再读 `mixed()`：上传提交序号传给 `graph.execute()`，图返回的 `execution.submissions.span()` 传给后续读回提交。CPU 只在最后等待一次。这样可以只替换已有渲染器中的一个阶段。详见[图外同步](../../docs/task-graph.md)。

关闭 `HATSUNE_BUILD_TASK_GRAPH` 后仍可运行默认的 `--manual`。[测试](tests/check.py)既检查光晕及原图亮度，也逐字节比较可用路径的 PPM 像素。

[学习路线](../README.md) · 下一步：[05 · GPU Particles](../05_gpu_particles/README.md)
