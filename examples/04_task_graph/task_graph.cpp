#include "bloom.hpp"
#include <hatsune/utils/task_graph.hpp>

// Same two tasks whether the surrounding copies belong to the graph or to the caller.
static void add_bloom(hs::TaskGraph & graph, Bloom const & bloom, hs::TaskBufferView source, hs::TaskBufferView output)
{
    auto blur = graph.create_task_buffer({.size = scratch_bytes, .name = "horizontal blur"});
    auto filter = [=, &bloom](hs::TaskInterface ti)
    {
        horizontal::Params params{.size = {width, height}};
        ti.bind(params.source, source);
        ti.bind(params.blur, blur);
        ti.recorder.set_pipeline(bloom.filter);
        ti.recorder.push_data(params);
        ti.recorder.dispatch(groups(horizontal::thread_group_size));
    };
    graph.add_task(hs::ComputeTask("bright pass + horizontal").reads(source).writes(blur).executes(filter));
    auto composite = [=, &bloom](hs::TaskInterface ti)
    {
        combine::Params params{.size = {width, height}};
        ti.bind(params.source, source);
        ti.bind(params.blur, blur);
        ti.bind(params.output, output);
        ti.recorder.set_pipeline(bloom.composite);
        ti.recorder.push_data(params);
        ti.recorder.dispatch(groups(combine::thread_group_size));
    };
    graph.add_task(hs::ComputeTask("vertical + composite").reads(source, blur).writes(output).executes(composite));
}

void Bloom::graph()
{
    auto graph = hs::TaskGraph({.device = device, .name = "Bloom"});
    auto input = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = upload, .name = "upload"}));
    auto result = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = readback, .name = "readback"}));
    auto source = graph.create_task_buffer({.size = bytes, .name = "source"});
    auto output = graph.create_task_buffer({.size = bytes, .name = "output"});
    graph.copy_buffer_to_buffer({.src_buffer = input, .dst_buffer = source});
    add_bloom(graph, *this, source, output);
    graph.copy_buffer_to_buffer({.src_buffer = output, .dst_buffer = result});
    graph.add_task(hs::TransferTask("host").reads(hs::TaskStages::HOST, result).executes([](hs::TaskInterface) {}));
    graph.submit();
    graph.complete();
    graph.execute().wait(device);
}

void Bloom::mixed()
{
    auto source = device.create_buffer({.size = bytes});
    auto output = device.create_buffer({.size = bytes});
    auto graph = hs::TaskGraph({.device = device, .name = "Bloom only"});
    auto input = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = source, .name = "source"}));
    auto result = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = output, .name = "output"}));
    add_bloom(graph, *this, input, result);
    graph.submit();
    graph.complete();

    auto before = device.create_command_recorder({});
    before.copy_buffer_to_buffer({.src_buffer = upload, .dst_buffer = source, .size = bytes});
    auto uploaded = device.submit_commands({.command_lists = std::array{before.complete_current_commands()}});
    auto execution = graph.execute(std::array{std::pair{hs::QUEUE_MAIN, uploaded}});

    auto after = device.create_command_recorder({});
    after.copy_buffer_to_buffer({.src_buffer = output, .dst_buffer = readback, .size = bytes});
    after.pipeline_barrier({.src_access = hs::AccessConsts::TRANSFER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
    auto copied = device.submit_commands({
        .command_lists = std::array{after.complete_current_commands()},
        .wait_queue_submit_indices = execution.submissions.span(),
    });
    // The only host wait in the whole chain.
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = copied});
    device.destroy_buffer(source);
    device.destroy_buffer(output);
}
