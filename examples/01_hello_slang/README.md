# 01 · Hello Slang

![GPU 计算生成的 Mandelbrot 集](preview.webp)

第一个程序只做一件事：在 GPU 上计算一幅 801×451 的 Mandelbrot 图像，把像素写进 Buffer，然后由 CPU 保存为 PPM。不需要窗口、交换链、图像布局或 TaskGraph。

在仓库根目录使用[默认预设](../../docs/build.md)（`HATSUNE_BUILD_OFFLINE=ON`）：

```sh
cmake --preset hatsune
cmake --build --preset hatsune --target hatsune_hello_slang
./build/hatsune/examples/01_hello_slang/hatsune_hello_slang build/mandelbrot.ppm
ctest --preset hatsune -R '^hello_slang$'
```

1. 从 [mandelbrot.slang](mandelbrot.slang) 的 `Params` 和 `paint` 开始。每个线程写一个打包的 RGBA8 像素。`[numthreads(8, 8, 1)]` 决定了组大小，边缘线程需要检查越界。
2. [CMakeLists.txt](CMakeLists.txt) 中的 `hatsune_compile_shader` 生成 `mandelbrot.spv.hpp` 和参数头。对照 [main.cpp](main.cpp) 里的 `shader::Params`、`shader::thread_group_size` 与 Slang 声明。GPU 地址来自 `device.device_address()`，不能把 CPU 指针直接填进去。
3. `COMPUTE_SHADER_WRITE → HOST_READ` 让写入对主机可见，`wait_on_submit()` 等待本次 GPU 工作完成。最后只把 RGB 三个通道写入文件。

试着把工作组改成 `16, 8, 1` 并重新构建。C++ 无需同步修改常量，[测试](tests/check.py)会检查中心、边缘和颜色变化。

[学习路线](../README.md) · 下一步：[02 · Hello Triangle](../02_hello_triangle/README.md)
