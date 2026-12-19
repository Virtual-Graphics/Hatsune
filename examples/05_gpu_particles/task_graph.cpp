#include "particles.hpp"
#include <hatsune/utils/task_graph.hpp>

void Galaxy::graph(hs::u32 steps)
{
    hs::u32 step = 0;
    auto graph = hs::TaskGraph({.device = device, .name = "Galaxy"});
    auto state = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = positions, .name = "positions"}));
    auto output = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = pixels, .name = "pixels"}));
    auto density = graph.create_task_buffer({.size = bytes, .name = "density"});
    graph.clear_buffer({.buffer = density});
    auto update = [=, this, &step](hs::TaskInterface ti)
    {
        advance::Params params{.size = {width, height}, .count = count, .step = step};
        ti.bind(params.positions, state);
        ti.bind(params.density, density);
        ti.recorder.set_pipeline(simulate);
        ti.recorder.push_data(params);
        ti.recorder.dispatch(particles);
    };
    graph.add_task(hs::ComputeTask("advance").reads_writes(state, density).executes(update));
    auto colorize = [=, this](hs::TaskInterface ti)
    {
        resolve::Params params{.size = {width, height}};
        ti.bind(params.density, density);
        ti.bind(params.pixels, output);
        ti.recorder.set_pipeline(shade);
        ti.recorder.push_data(params);
        ti.recorder.dispatch(screen);
    };
    graph.add_task(hs::ComputeTask("resolve").reads(density).writes(output).executes(colorize));
    graph.add_task(hs::TransferTask("host").reads(hs::TaskStages::HOST, output).executes([](hs::TaskInterface) {}));
    graph.submit();
    graph.complete();

    // Replay the same graph. Only the final image needs a CPU wait.
    hs::TaskGraphExecution previous;
    for (; step < steps; ++step)
        previous = graph.execute(previous.submissions.span());
    previous.wait(device);
}
