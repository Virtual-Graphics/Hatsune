# Slang 与宿主程序

先运行 [01 · Hello Slang](../examples/01_hello_slang/README.md) 查看生成参数和工作组尺寸，再看 [03 · Bindless Scene](../examples/03_bindless_scene/scene.slang) 如何在一次绘制中按实例选择纹理。

## 着色器与参数

公共类型 `RasterPipeline` 和 `ComputePipeline` 持有 Shader Object，光栅状态在绑定时动态设置。Slang 中的 `[[vk::binding]]` 由 Vulkan 在创建着色器时映射到设备的资源堆或采样器堆，不需要用户分配描述符集。Slang 仍用 `[[vk::push_constant]]` 声明参数块，命令端使用 `vkCmdPushDataEXT`：

```cpp
// 创建时指定 .push_data_size = sizeof(Params)，须为 4 的倍数且不超过 256。
recorder.set_pipeline(compute);
recorder.push_data(params);
recorder.dispatch({1, 1, 1});
```

[离屏回归](../tests/shader_objects/main.cpp) 用三角形填满颜色附件，通过独立图像视图和采样器读出 `39`，再通过存储图像写入 `46`，同时验证 `BufferId` 到设备地址的映射。

[08 · Mesh Shading](../examples/08_mesh_shading/README.md) 展示了如何让同一个 Mesh 入口接收两种输入：直接使用工作组编号，或从 Task Shader 的 payload 中取出压缩后的网格簇编号。两条路径都可独立于 TaskGraph 使用。

[Mesh/Task 回归](../tests/mesh_shader/main.cpp) 在一次动态渲染中依次执行直接 Mesh 绘制、间接 Task + Mesh 绘制和带计数的间接 Mesh 绘制。三个像素应分别读回 `39, 46, 39`，用于检查 Task 的 payload 传递，以及切回纯 Mesh 时是否已解绑 Task。运行时 Slang 和离线 SPIR-V 使用同一套检查。

## 从 Slang 生成 C++ 类型和离线 SPIR-V

[引入 Hatsune](build.md#在独立工程中使用) 后，可以对同一个目标多次调用 `hatsune_compile_shader`，每个入口给一个唯一的 `NAME`：

```cmake
target_link_libraries(my_app PRIVATE hatsune::core)
hatsune_compile_shader(my_app NAME fill SOURCE fill.slang ENTRY fill
    DEFINES USE_BINDLESS=1 USE_IMAGE=0 INCLUDE_DIRECTORIES shaders)
```

`SOURCE` 相对调用者的源码目录。示例假设 `fill.slang` 在当前目录，`shaders/` 用于搜索额外的 include。`slangc` 编译 SPIR-V 1.6 并输出反射和 include 依赖；[生成器](../tools/slang_codegen.py) 在构建目录生成两份头文件。只需要宿主布局时包含 `<hatsune_shaders/fill.hpp>`；离线版本包含 `<hatsune_shaders/fill.spv.hpp>`，它同时提供布局和内嵌字节码。以 [fill.slang](../tests/slang_task_graph/fill.slang) 为例：

```cpp
#include <hatsune_shaders/fill.spv.hpp>
namespace fill = hatsune::shaders::fill;

auto pipeline = device.create_compute_pipeline({
    .shader_info = fill::shader_info(),
    .push_data_size = fill::push_data_size,
});
recorder.set_pipeline(pipeline);
recorder.push_data(fill::Params{.destination = output}); // output 是 BufferId
recorder.dispatch({64 / fill::thread_group_size[0], 1, 1});
```

`Params` 由单个全局 `[[vk::push_constant]] ConstantBuffer<T>` 生成。支持 32/64 位整数和浮点、向量、浮点矩阵、嵌套结构、定长多维数组、设备指针、`BufferId`、`ImageViewId`、`SamplerId` 和 `TlasId`。生成器逐层验证偏移、大小和数组步长，允许 C++ 尾部对齐填充；如果 Slang 把下一个字段放进了嵌套结构的尾部填充，或布局无法确认，生成器会报错而不生成错误的 C++ 类型。无参数块时生成 `push_data_size = 0` 和 `push_layout = ""`，不生成 `Params`。`heap_bindings` 列出该入口使用的堆绑定编号，`source_entry` 是 Slang 入口名；`shader_info()` 使用 SPIR-V 的入口名 `main`。

运行时编译与离线编译都使用标量布局，矩阵默认列主序。`ShaderMatrix` 用 `matrix(row, column)` 访问，索引顺序和 Slang 的 `matrix[row][column]` 一致。Slang JSON 不含显式主序，生成器从对应 SPIR-V 参数块读取矩阵装饰，检查步长；无法取得装饰时不猜测。见[运行时与离线读回测试](../tests/slang_layout/main.cpp)。

## 单独导出缓冲区结构体

只需要 C++ 数据布局时，无需为每个结构体编写 Shader 入口或把它塞进 Push Data。在可被 `#include` 的 Slang 文件中声明类型，然后显式列出要导出的缓冲区元素：

```slang
// records.slang
struct Particle { float3 position; float mass; };
struct Simulation { Particle* particles; uint count; };
```

```cmake
hatsune_generate_shader_types(my_app SOURCE records.slang TYPES Particle Simulation)
```

```cpp
#include <hatsune_shaders/records.hpp>
namespace gpu = hatsune::shaders::records;
std::array<gpu::Particle, 2> particles{};
particles[1].position = {1.f, 2.f, 3.f};
gpu::Simulation simulation{.particles = device.device_address(buffer).value(), .count = 2};
```

`NAME` 默认为文件名去掉 `.slang`，可以显式覆盖；同一目标的类型导出和入口编译使用不同的 `NAME`。`DEFINES`、`INCLUDE_DIRECTORIES` 和 include 依赖跟踪与 `hatsune_compile_shader` 一致。**使用这些结构的入口必须用相同的布局选项和宏定义编译**。这项功能只依赖构建时的 `slangc` 和 Python，不要求链接 `shader_manager`。

- `TYPES` 接受不带命名空间的具名结构体。按值嵌套的结构体自动生成并去重；指针映射为 `hatsune::DeviceAddress`，不会隐式导出指针目标。上例若只列 `Simulation`，不会生成 `Particle`。支持的字段类型与 Push Data 相同，但缓冲区记录没有 256 字节上限。
- 构建时生成一个只用于反射的计算入口，把每个类型作为 `RWStructuredBuffer` 元素。生成器按绑定定位 SPIR-V 中的记录，核对字段偏移、矩阵主序和记录数组步长，包括尾部填充。最终接口只有 `.hpp`，不需要运行这个入口，也不占用应用的描述符。见[实际设备指针读回](../tests/slang_layout)。
- 这是构建时布局校验，不是运行时指针追踪。修改共享类型后需要重新构建宿主和依赖它的着色器。使用 TaskGraph 时仍需声明指针引用的缓冲区和纹理访问。

## 运行时编译与布局校验

运行时编译需要链接 `hatsune::shader_manager`，生成的头文件只需选用布局版本。将同一计算入口的 `push_layout`、`thread_group_size` 和 `push_data_size` 一起传给 `PipelineManager`，并保持编译宏与构建期一致。

构建期的 `hatsune_compile_shader` 自动添加 Hatsune 的 include 目录。运行时则由应用指定 `root_paths`：如果着色器引用 `<hatsune/hatsune.slang>`，开发时可使用 `hatsune::shader_manager` 提供的 `HATSUNE_SHADER_INCLUDE_DIR`，部署时可改为应用自带的 include 目录。这样静态库不需要记住构建机器的源码路径。以下假设程序从 `fill.slang` 所在目录启动：

```cpp
#include <hatsune/utils/pipeline_manager.hpp>
#include <hatsune_shaders/fill.hpp>
namespace fill = hatsune::shaders::fill;

auto manager = hatsune::PipelineManager({.device = device, .root_paths = {".", HATSUNE_SHADER_INCLUDE_DIR}});
auto result = manager.add_compute_pipeline({
    .source = hatsune::ShaderFile{"fill.slang"},
    .entry_point = fill::source_entry,
    .defines = {{"USE_BINDLESS", "1"}, {"USE_IMAGE", "0"}},
    .expected_push_layout = fill::push_layout,
    .expected_thread_group_size = fill::thread_group_size,
    .push_data_size = fill::push_data_size,
});
```

编译器会检查 Push Data 范围，声明的大小也参与缓存键计算。传入 `expected_push_layout` 后，首次编译和命中磁盘缓存时都会按入口核对字段名、顺序、偏移、类型、数组长度和步长、矩阵维度和主序。布局不匹配时，即使总大小不变也会报错，诊断指出阶段和首个不同的字段。**传入空字符串要求没有参数块；省略该字段则不指定构建期布局**。图形和光追通过各阶段的 `ShaderCompileInfo` 指定同一选项。校验不跟踪指针所指缓冲区的内部布局。

`expected_thread_group_size` 校验计算入口的 `[numthreads(x, y, z)]`，不是硬件子组大小。首次编译和缓存命中都会逐轴比较；即使线程总数相同，`8×4×1` 和 `4×8×1` 也不兼容。省略它时，首次成功编译确定热重载的工作组大小，不会验证构建期的派发假设。

无论是否指定构建期布局，`reload_all()` 和 `reload_all_parallel()` 都会对照正在使用的管线检查各阶段布局及计算工作组大小。遇到不兼容的变更时返回 `PipelineReloadError` 并保留原管线；并行重载中，其他兼容的管线仍可更新。要采用新的参数布局或工作组大小，请重新生成头文件并构建宿主程序。见[布局测试](../tests/slang_layout/main.cpp)和[热重载测试](../tests/slang_reload/main.cpp)。

使用图资源填充生成的字段，见 [TaskGraph 参数绑定](task-graph.md)。光追管线重载后还要重建 [Shader Binding Table](../examples/09_ray_tracing/README.md)。
