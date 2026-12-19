#include "city.hpp"
#include <hatsune/utils/task_graph.hpp>

void City::graph()
{
    auto graph = hs::TaskGraph({.device = device, .name = "City"});
    auto count = graph.create_task_buffer({.size = sizeof(hs::u32), .name = "draw count"});
    auto commands = graph.create_task_buffer({.size = command_bytes, .name = "commands"});
    auto visible = graph.create_task_buffer({.size = visible_bytes, .name = "visible buildings"});
    auto color = graph.create_task_image({.format = color_format, .size = size, .name = "color"});
    auto depth = graph.create_task_image({.format = depth_format, .size = size, .name = "depth"});
    auto output = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = pixels, .name = "pixels"}));
    auto stats = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = statistics, .name = "statistics"}));

    graph.clear_buffer({.buffer = count, .clear_value = 0});
    auto build_commands = [=, this](hs::TaskInterface ti)
    {
        cs::Params params{.side = side};
        ti.bind(params.visible, visible);
        ti.bind(params.commands, commands);
        ti.bind(params.count, count);
        cull(ti.recorder, params);
    };
    graph.add_task(hs::ComputeTask("cull").reads_writes(count).writes(visible, commands).executes(build_commands));
    auto render = [=, this](hs::TaskInterface ti)
    {
        vs::Params params{.side = side};
        ti.bind(params.visible, visible);
        draw(ti.recorder, params, ti.id(commands), ti.id(count), ti.view(color), ti.view(depth));
    };
    graph.add_task(hs::RasterTask("draw city")
                       .reads(hs::TaskStages::VERTEX_SHADER, visible)
                       .reads(hs::TaskStages::INDIRECT_COMMAND_READ, commands, count)
                       .writes(hs::TaskStages::COLOR_ATTACHMENT, color)
                       .writes(hs::TaskStages::DEPTH_STENCIL_ATTACHMENT, depth)
                       .executes(render));
    auto capture = [=](hs::TaskInterface ti)
    {
        ti.recorder.copy_image_to_buffer({.src_image = ti.id(color), .image_extent = size, .dst_buffer = ti.id(output)});
    };
    graph.add_task(hs::TransferTask("capture").reads(color).writes(output).executes(capture));
    graph.copy_buffer_to_buffer({.src_buffer = count, .dst_buffer = stats});
    graph.add_task(hs::TransferTask("host").reads(hs::TaskStages::HOST, output, stats).executes([](hs::TaskInterface) {}));
    graph.submit();
    graph.complete();
    graph.execute().wait(device);
}
