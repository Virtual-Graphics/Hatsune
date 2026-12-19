# 08 · Mesh Shading：日落山谷

![使用 Task + Mesh Shader 渲染的雪山与河谷](preview.webp)

同一片山谷，直接发射 **2,795** 个 Mesh 工作组，或先通过 Task Shader 保守剔除，再发射 **1,284** 个。两种方式产生相同的 1280×720 图像。数字来自 Mesh Shader 写回的网格簇标记，不是 CPU 预测，也不是性能测量。

## 运行

在仓库根目录使用[默认预设](../../docs/build.md)。需要 `HATSUNE_BUILD_OFFLINE=ON` 和支持 Mesh **及** Task Shader 的设备。Hatsune 的 `MESH_SHADER` 能力同时检查这两个阶段，即使只运行 `--mesh-only` 也是如此。没有合适设备时返回 `77`，CTest 记为跳过。不需要 GLFW、外部模型、光追或运行时 Slang。

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_mesh_shading
valley=./build/hatsune/examples/08_mesh_shading/hatsune_mesh_shading
"$valley" --mesh-only build/direct.ppm
"$valley" --task build/valley.ppm
"$valley" --task --meshlets build/tiles.ppm
"$valley" --graph --task build/graph.ppm
ctest --preset hatsune -R '^mesh_shading$' -V
```

两个选择互相独立：

| 参数 | 控制什么 | 默认值 |
| --- | --- | --- |
| `--mesh-only` / `--task` | GPU 上直接发射 Mesh 工作组，或先在 Task Shader 内剔除与压缩 | `--task` |
| `--manual` / `--graph` | CPU 端显式录制屏障，或让 TaskGraph 调度资源访问 | `--manual` |

任意组合都可追加 `--meshlets`，按网格簇的原始 ID 着色。最后可传输出路径，省略时写入 `valley.ppm`。关闭 `HATSUNE_BUILD_TASK_GRAPH` 后只移除 `--graph`，两种 GPU 路径都保留。

![按原始网格簇编号着色，同一格中的三角形共享一个颜色基调](meshlets.webp)

## 从哪里读代码

1. **先看直接绘制。** [main.cpp](main.cpp) 的 `Terrain::draw()` 在同一次动态渲染中先用普通 Vertex Shader 画[天空](sky.slang)，再切换到 Mesh Shader 生成地形。`--mesh-only` 让每个工作组的 `group.x` 直接对应 65×43 地块中的一个。
2. **一个工作组生成一个网格簇。** [terrain.slang](terrain.slang) 的 `emitTile()` 用 64 个线程输出 8×8 个顶点，前 49 个线程各输出两个三角形。相邻网格簇从同一个整数格点计算共享边上的顶点，避免接缝。无需预先上传顶点或索引缓冲区。
3. **再读 Task Shader。** `cull()` 每组检查 32 个候选地块。左右平面和远平面的判断只依赖水平位置与距离，因此可以先剔除整块，再计算山体高度。幸存 ID 通过组内原子加压入 payload，`DispatchMesh()` 只发射所需的 Mesh 工作组。此时 `group.x` 是本批次内的编号，必须用 `input.ids[group.x]` 找回原始地块。远处、被遮挡或在画面上下方的部分地块仍可能被发射，这里没有做遮挡剔除。
4. **最后比较同步。** [手动路径](manual.cpp)与[图路径](task_graph.cpp)共用 `Terrain::draw()`。清零后的标记缓冲区由 Mesh 阶段写入，颜色附件由复制命令读回；图只需要知道这些资源访问。Task 与 Mesh 之间的 payload 在一次 Draw 内传递，不是两项 TaskGraph 任务，也不需要图缓冲区。

与 [06 · GPU Driven](../06_gpu_driven/README.md) 对比：06 的可见列表和间接命令保存在缓冲区，后续绘制命令会读取它们。这里的可见列表只在当前 Task 工作组及其发射的 Mesh 工作组之间使用。写回的标记仅用于观测，不参与绘制决策。

[示例回归](tests/check.py)独立计算保守剔除应保留的数量，检查太阳、河面与山体像素，并分别对比正常和分色视图。默认预设覆盖两种调度 × 两种发射方式 × 两种着色方式，共八种组合。

[学习路线](../README.md) · 下一步：[09 · Ray Tracing](../09_ray_tracing/README.md)
