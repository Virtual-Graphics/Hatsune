# TaskGraph：声明依赖，显式录制命令

[TaskGraph](../include/hatsune/utils/task_graph.hpp) 根据任务声明的访问安排执行顺序、跨任务同步和临时资源的生命周期。回调使用普通 `CommandRecorder`。可以只把一部分工作放进图，其余工作继续手动提交。

以 [Orrery 的 Forward 和 Sky](../examples/07_realtime_renderer/renderer.cpp) 为例：两个任务使用同一对颜色与深度附件。Forward 声明写入，Sky 声明读写。图负责建立前后依赖；回调分别指定 `CLEAR` 和 `LOAD`，决定深度测试、管线与绘制命令。任务内部的命令依赖仍由录制者处理。

## 声明访问与绑定参数

下面的[计算任务](../tests/slang_task_graph/main.cpp)使用[由 Slang 生成的 `fill::Params`](slang.md)。创建任务时声明访问，执行时才解析资源，因此图回放不会把首次录制的地址写死：

```cpp
// output 是图内的 TaskBufferView，pipeline 的生命周期覆盖图执行。
graph.add_task(hatsune::ComputeTask("fill").writes(output).executes(
    [output, &pipeline](hatsune::TaskInterface ti) {
        fill::Params params{};
        ti.bind(params.destination, output);
        ti.recorder.set_pipeline(pipeline);
        ti.recorder.push_data(params);
        ti.recorder.dispatch({64 / fill::thread_group_size[0], 1, 1});
    }));
```

`bind` 根据目标字段的 C++ 类型选用 `BufferId` 或缓冲区 `DeviceAddress`，也支持 `ImageViewId` 和 `TlasId`。图像默认沿用原视图类型，也可以显式指定，例如 `.writes(hatsune::ImageViewType::REGULAR_2D, output)`。对嵌套字段和数组元素可直接传入 `params.items[i].buffer`。`DeviceAddress` 仍是 `u64` 别名，不能靠重载区分普通 64 位整数和地址。采样器等非图资源直接赋值，图的读写依赖、阶段和同步范围仍由任务声明决定，不从字段推断。

`.reads()`、`.writes()` 等使用任务的默认阶段，也可以把 `TaskStages` 放在第一个参数。`.samples()` 只接受图像。需要逐 mip 视图时，先取 `auto slice = image.mips(1, 2);`，再声明 `.samples(slice).as_mip_array()`。执行时用 `ti.bind(field, slice, i)` 访问切片内第 `i` 个视图。

`.executes()` 消耗任务并将回调交给图，可以捕获 `std::unique_ptr` 等只移动对象。回放复用同一份回调，图释放时销毁捕获；引用捕获的生命周期仍由调用者负责。见[图回放测试](../tests/task_graph_replay/main.cpp)。

图不会沿任意 GPU 指针推导隐藏依赖。例如，遍历 TLAS 时还要声明读取它引用的 BLAS，见[光追图](../examples/09_ray_tracing/graph.cpp)。

## 提交与外部同步

[04 · Bloom](../examples/04_task_graph/README.md) 用相同的着色器和输入对照手动、图与混合提交。[05 · 粒子回放](../examples/05_gpu_particles/task_graph.cpp) 把上一步的提交序号传给下一步；[06 · GPU 驱动绘制](../examples/06_gpu_driven/task_graph.cpp) 分别声明可见列表与间接命令的消费者。

`graph.submit()` 结束当前分段，下一段的所有队列都会等待上一段。需要呈现时，在最后一次使用交换链图像的分段后调用 `graph.present()`（默认主队列），然后用 `graph.complete()` 编译。图接管交换链的获取等待与呈现信号，不接收额外命令列表或外部信号量指针。

手动命令和外部信号量用 `device.submit_commands()` 提交。通过**同一设备上已经提交**的队列序号连接图，两端都不需要 CPU 等待：

```cpp
auto const index = device.submit_commands({.queue = queue, .command_lists = commands});
auto const execution = graph.execute(std::array{std::pair{queue, index}});
device.submit_commands({
    .signal_timeline_semaphores = std::array{std::pair{done, hatsune::u64{1}}},
    .wait_queue_submit_indices = execution.submissions.span(),
});
```

传给 `execute()` 的依赖仅用于本次回放的第一段，按队列取最大值并与图推导出的等待合并，也可以传入另一张图的 `execution.submissions.span()`。调用者仍需声明正确的资源访问和图外图像布局。见[跨队列回归](../tests/task_graph_submission/main.cpp)。

## 等待一张图完成

`TaskGraph::execute()` 异步提交，返回 `TaskGraphExecution`，记录本次执行在每条使用过的队列上的最后一个提交序号。CPU 读回前既要在图中声明 `.reads(hatsune::TaskStages::HOST, ...)`，也要等待提交完成。无需等待整个设备空闲。

```cpp
auto const execution = graph.execute();
execution.wait(device);
```

## 上传内存与非阻塞查询

图执行后会自动标记 `ti.allocator` 的上传批次。自行使用 [RingBuffer](../include/hatsune/utils/mem.hpp) 时，应在最后一个消费者提交后调用 `reuse_memory_after_pending_submits()`；只有标记时所有队列的提交都完成后才能复用该批空间。`allocate()` 不阻塞，空间不足时返回 `std::nullopt`，不会覆盖未标记或仍在使用的数据。

手动提交使用 `vkQueueSubmit2`，`CommandSubmitInfo` 的数组字段都是 `std::span`，只需在 `submit_commands()` 调用期间有效。`device.wait_on_submit({.queue = queue, .queue_submit_index = index, .timeout = 0})` 可以非阻塞地查询进度：已完成返回 `true`，超时返回 `false`。省略 `timeout` 时等待完成。
