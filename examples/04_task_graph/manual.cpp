#include "bloom.hpp"

void Bloom::manual()
{
    auto source = device.create_buffer({.size = bytes});
    auto blur = device.create_buffer({.size = scratch_bytes});
    auto output = device.create_buffer({.size = bytes});
    auto cmd = device.create_command_recorder({});
    cmd.copy_buffer_to_buffer({.src_buffer = upload, .dst_buffer = source, .size = bytes});
    cmd.pipeline_barrier({.src_access = hs::AccessConsts::TRANSFER_WRITE, .dst_access = hs::AccessConsts::COMPUTE_SHADER_READ});

    cmd.set_pipeline(filter);
    cmd.push_data(horizontal::Params{.source = device.device_address(source).value(),
                                     .blur = device.device_address(blur).value(),
                                     .size = {width, height}});
    cmd.dispatch(groups(horizontal::thread_group_size));
    cmd.pipeline_barrier({.src_access = hs::AccessConsts::COMPUTE_SHADER_WRITE, .dst_access = hs::AccessConsts::COMPUTE_SHADER_READ});

    cmd.set_pipeline(composite);
    cmd.push_data(combine::Params{.source = device.device_address(source).value(),
                                  .blur = device.device_address(blur).value(),
                                  .output = device.device_address(output).value(),
                                  .size = {width, height}});
    cmd.dispatch(groups(combine::thread_group_size));
    cmd.pipeline_barrier({.src_access = hs::AccessConsts::COMPUTE_SHADER_WRITE, .dst_access = hs::AccessConsts::TRANSFER_READ});
    cmd.copy_buffer_to_buffer({.src_buffer = output, .dst_buffer = readback, .size = bytes});
    cmd.pipeline_barrier({.src_access = hs::AccessConsts::TRANSFER_WRITE, .dst_access = hs::AccessConsts::HOST_READ});
    auto index = device.submit_commands({.command_lists = std::array{cmd.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
    device.destroy_buffer(source);
    device.destroy_buffer(blur);
    device.destroy_buffer(output);
}
