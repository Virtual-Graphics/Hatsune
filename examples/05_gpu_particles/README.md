# 05 · GPU Particles：回放与跨步状态

![65,536 个粒子在第 12 步形成螺旋星系](preview.webp)

[粒子着色器](particles.slang)在第一步生成 65,536 个粒子，之后读取上一步的位置。每一步先清零密度，再沿粒子轨迹原子累加，最后把密度映射成颜色。输出是最后一步的 960×540 快照，不需要窗口。

在仓库根目录使用[默认预设](../../docs/build.md)，末尾的步数可选，范围 1–120，默认 12：

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_gpu_particles
galaxy=./build/hatsune/examples/05_gpu_particles/hatsune_gpu_particles
"$galaxy" --manual build/first.ppm 1
"$galaxy" --manual build/galaxy.ppm 12
"$galaxy" --graph build/replay.ppm 12
ctest --preset hatsune -R '^gpu_particles$' -V
```

- [手动路径](manual.cpp)在一个命令列表里录制所有步。每次复用密度缓冲区前，要等前一步读完；位置数据则要保留。
- [图路径](task_graph.cpp)只调用一次 `complete()`。外部 `positions` 保存跨步状态，图内 `density` 是临时资源。回调按引用读取 `step`，每次执行把上一次提交序号作为依赖，最后才等 CPU 读回。关闭 TaskGraph 后只编译手动路径。
- [测试](tests/check.py)分别对照第 1 步和第 12 步的两种结果，并检查两个时刻确实不同。如果每次回放重新初始化位置，单看最终画面可能发现不了错误。

从这个示例开始使用可选的 [PPM 写入工具](../common/ppm.hpp)，它不访问设备、不提交命令，也不决定何时推进模拟。

[学习路线](../README.md) · 下一步：[06 · GPU Driven](../06_gpu_driven/README.md)
