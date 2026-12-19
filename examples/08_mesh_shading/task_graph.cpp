#include "terrain.hpp"
#include <hatsune/utils/task_graph.hpp>

void Terrain::graph()
{
    auto graph = hs::TaskGraph({.device = device, .name = "Valley"});
    auto color = graph.create_task_image({.format = color_format, .size = extent, .name = "color"});
    auto depth = graph.create_task_image({.format = depth_format, .size = extent, .name = "depth"});
    auto output = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = pixels, .name = "pixels"}));
    auto emitted = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = flags, .name = "meshlet flags"}));
    graph.clear_buffer({.buffer = emitted});
    auto render = [=, this](hs::TaskInterface ti)
    {
        draw(ti.recorder, ti.view(color), ti.view(depth), ti.device_address(emitted).value());
    };
    // The payload stays inside one draw. Only Mesh writes the external flags.
    graph.add_task(hs::RasterTask("sky and terrain")
                       .writes(hs::TaskStages::MESH_SHADER, emitted)
                       .writes(hs::TaskStages::COLOR_ATTACHMENT, color)
                       .writes(hs::TaskStages::DEPTH_STENCIL_ATTACHMENT, depth)
                       .executes(render));
    auto capture = [=](hs::TaskInterface ti)
    {
        ti.recorder.copy_image_to_buffer({.src_image = ti.id(color), .image_extent = extent, .dst_buffer = ti.id(output)});
    };
    graph.add_task(hs::TransferTask("capture").reads(color).writes(output).executes(capture));
    graph.add_task(hs::TransferTask("host").reads(hs::TaskStages::HOST, output, emitted).executes([](hs::TaskInterface) {}));
    graph.submit();
    graph.complete();
    graph.execute().wait(device);
}
