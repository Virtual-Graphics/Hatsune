# 07 · Orrery · 实时机械星盘

![Hatsune 离屏渲染的机械星盘、悬浮晶体和落日湖面](preview.webp)

这个示例使用 TaskGraph 和运行时 Slang，不需要光追硬件或外部模型。窗口模式需要带对应原生后端的 GLFW 3.4+。未找到 GLFW 时仍可构建、离屏渲染和运行像素测试。

## 运行

在仓库根目录执行。需要 `HATSUNE_BUILD_EXAMPLES`、`HATSUNE_BUILD_TASK_GRAPH` 和 `HATSUNE_BUILD_SHADER_MANAGER`。完整依赖见[构建指南](../../docs/build.md)。

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_realtime_renderer
renderer=./build/hatsune/examples/07_realtime_renderer/hatsune_realtime_renderer
"$renderer"                        # 交互窗口
"$renderer" --capture build/orrery.ppm   # 无窗口，输出 1280×720 的初始画面
```

左键拖动或 `WASD` 环绕，滚轮缩放，`Q` / `E` 调整曝光，空格暂停动画，`R` 重置视图，`Esc` 退出。窗口运行时可编辑 `.slang` 文件，编译失败会保留当前管线。修改参数布局或计算工作组大小后需要重新构建宿主程序。

## 从哪里读代码

- [main.cpp](main.cpp)：选择窗口或离屏输出，二者使用同一套渲染逻辑。
- [scene.cpp](scene.cpp)：程序化生成网格和纹理，使用显式命令一次性上传，不经过 TaskGraph。
- [scene.slang](scene.slang)：通过设备地址拉取顶点，以 Bindless ID 读取姿态和纹理。
- [tonemap.slang](tonemap.slang) 与 [composite.slang](composite.slang)：计算工作组的边缘检查，以及窗口合成时的颜色编码。

[渲染图](renderer.cpp)先上传物体姿态，再绘制 HDR 场景和天空，用计算着色器做色调映射，最后选择窗口合成或离屏读回。[窗口循环](window.cpp)管理两个可复用的帧槽。每个槽持有自己的图和完成信号，不依赖交换链返回的图像索引。动态渲染的 `CLEAR`、`LOAD` 和绘制命令由示例显式录制，TaskGraph 根据声明的资源访问安排同步。

## 验证

```sh
cmake --build --preset hatsune --target hatsune_realtime_renderer hatsune_test_realtime_renderer
ctest --preset hatsune -L realtime -V
```

[像素回归](tests/main.cpp)用 383×217 的离屏图像检查边缘工作组、动画、曝光和图回放。可用窗口后端还会注册 `--smoke` 测试：第 5 帧后改变窗口大小，第 12 帧后检查呈现时间线。

[学习路线](../README.md) · 下一步：[08 · Mesh Shading](../08_mesh_shading/README.md)
