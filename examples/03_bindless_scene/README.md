# 03 · Bindless Scene

![同一批材质在两排球体之间复用](preview.webp)

用一次实例化绘制表现六颗球。第一排是条纹、棋盘、圆点，第二排改变顺序并缩小半径。示例用四边形上的片元计算球面，不需要模型、窗口或外部图片。

在仓库根目录使用[默认预设](../../docs/build.md)：

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_bindless_scene
./build/hatsune/examples/03_bindless_scene/hatsune_bindless_scene build/materials.ppm
ctest --preset hatsune -R '^bindless_scene$'
```

从 [main.cpp](main.cpp) 的 `balls` 开始，对照 [scene.slang](scene.slang) 中的两次索引：

1. `SV_InstanceID` 索引设备地址指向的 `float4` 数组，读取中心、半径、材质编号。
2. 材质编号选择 `params.materials` 中的 `ImageViewId`，`Texture2D<float4>::get()` 从设备资源堆取纹理，配合 `SamplerId` 采样。三项数组只是这个场景的材质表，不是资源堆的容量。

图像上传后的 `TRANSFER_WRITE → FRAGMENT_SHADER_READ` 和渲染后的读回屏障都在示例里直接录制。[测试](tests/check.py)检查两排球心的主色与背景。试着只改 `balls` 最后一列，观察同一次 Draw 中不同实例如何更换纹理。

[学习路线](../README.md) · 下一步：[04 · TaskGraph](../04_task_graph/README.md)
