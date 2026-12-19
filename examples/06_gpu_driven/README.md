# 06 · GPU Driven：由 GPU 决定画多少栋楼

![GPU 剔除后通过间接命令绘制的夜间城市](preview.webp)

在 128×128 的程序化城市中做正交视锥剔除。GPU 生成压缩后的可见列表、间接绘制命令和实际 Draw 数量。CPU 只发出一次 `draw_indirect_count()`，渲染结束后才读回统计信息。无需光追、Mesh Shader、窗口或外部模型。

在仓库根目录使用[默认预设](../../docs/build.md)。设备的 `max_draw_indirect_count` 需要至少为 16,384。

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_gpu_driven
city=./build/hatsune/examples/06_gpu_driven/hatsune_gpu_driven
"$city" --manual build/city.ppm
"$city" --graph build/city-graph.ppm
ctest --preset hatsune -R '^gpu_driven$' -V
```

1. [city.slang](city.slang) 的 `cull` 排除运河与视锥外的建筑。每栋保留的建筑通过一次原子加领取唯一槽位，向同一槽写入建筑 ID 和四个 `uint` 的绘制命令。
2. `firstVertex` 编码可见列表的槽位。顶点入口用 `SV_VulkanVertexID` 取得包含偏移的绝对索引，从而能在无顶点缓冲区的情况下生成两面墙和屋顶。
3. 对照[手动屏障](manual.cpp)和[图访问声明](task_graph.cpp)：`visible` 给 Vertex Shader 读，`commands` 和 `count` 给间接绘制阶段读。只声明顶点着色器读取不能覆盖间接命令。两条路径共用 [City::draw](main.cpp)，附件、深度测试和绘制方式都由示例决定。

[测试](tests/check.py)验证固定视角下的 `1013/16384 draws`、画面内容和两条路径的一致性。关闭 TaskGraph 后，手动模式仍然可用。

[学习路线](../README.md) · 下一步：[07 · Orrery](../07_realtime_renderer/README.md)
