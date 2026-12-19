#include "particles.hpp"

void Galaxy::manual(hs::u32 steps)
{
    using namespace hs::AccessConsts;
    auto density = device.create_buffer({.size = bytes});
    auto cmd = device.create_command_recorder({});
    for (hs::u32 step = 0; step < steps; ++step)
    {
        // Finish reading density before clearing it; carry positions across steps.
        if (step != 0)
            cmd.pipeline_barrier({.src_access = COMPUTE_SHADER_READ_WRITE, .dst_access = TRANSFER_WRITE | COMPUTE_SHADER_READ_WRITE});
        cmd.clear_buffer({.buffer = density, .size = bytes});
        cmd.pipeline_barrier({.src_access = TRANSFER_WRITE, .dst_access = COMPUTE_SHADER_READ_WRITE});
        cmd.set_pipeline(simulate);
        cmd.push_data(advance::Params{.positions = device.device_address(positions).value(), .density = density, .size = {width, height}, .count = count, .step = step});
        cmd.dispatch(particles);
        cmd.pipeline_barrier({.src_access = COMPUTE_SHADER_WRITE, .dst_access = COMPUTE_SHADER_READ});
        cmd.set_pipeline(shade);
        cmd.push_data(resolve::Params{.density = density, .pixels = device.device_address(pixels).value(), .size = {width, height}});
        cmd.dispatch(screen);
    }
    cmd.pipeline_barrier({.src_access = COMPUTE_SHADER_WRITE, .dst_access = HOST_READ});
    auto index = device.submit_commands({.command_lists = std::array{cmd.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
    device.destroy_buffer(density);
}
