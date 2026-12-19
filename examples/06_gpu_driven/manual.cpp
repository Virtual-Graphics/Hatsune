#include "city.hpp"

void City::manual()
{
    using namespace hs::AccessConsts;
    auto count = device.create_buffer({.size = sizeof(hs::u32)});
    auto visible = device.create_buffer({.size = visible_bytes});
    auto commands = device.create_buffer({.size = command_bytes});
    auto color = device.create_image({.format = color_format, .size = size, .usage = hs::ImageUsageFlagBits::COLOR_ATTACHMENT | hs::ImageUsageFlagBits::TRANSFER_SRC});
    auto depth = device.create_image({.format = depth_format, .size = size, .usage = hs::ImageUsageFlagBits::DEPTH_STENCIL_ATTACHMENT});
    auto cmd = device.create_command_recorder({});
    cmd.clear_buffer({.buffer = count, .size = sizeof(hs::u32), .clear_value = 0});
    cmd.pipeline_barrier({.src_access = TRANSFER_WRITE, .dst_access = COMPUTE_SHADER_READ_WRITE});
    auto list = device.device_address(visible).value();
    cull(cmd, {.visible = list, .commands = device.device_address(commands).value(), .count = count, .side = side});

    // The visible list, draw commands and statistics have different consumers.
    cmd.pipeline_barrier({.src_access = COMPUTE_SHADER_WRITE, .dst_access = VERTEX_SHADER_READ | INDIRECT_COMMAND_READ | TRANSFER_READ});
    cmd.pipeline_image_barrier({.dst_access = COLOR_ATTACHMENT_OUTPUT_WRITE, .image = color, .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
    cmd.pipeline_image_barrier({.dst_access = EARLY_FRAGMENT_TESTS_READ_WRITE | LATE_FRAGMENT_TESTS_READ_WRITE,
                                .image = depth,
                                .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
    draw(cmd, {.visible = list, .side = side}, commands, count, color.default_view(), depth.default_view());

    cmd.pipeline_barrier({.src_access = COLOR_ATTACHMENT_OUTPUT_WRITE, .dst_access = TRANSFER_READ});
    cmd.copy_image_to_buffer({.src_image = color, .image_extent = size, .dst_buffer = pixels});
    cmd.copy_buffer_to_buffer({.src_buffer = count, .dst_buffer = statistics, .size = sizeof(hs::u32)});
    cmd.pipeline_barrier({.src_access = TRANSFER_WRITE, .dst_access = HOST_READ});
    auto index = device.submit_commands({.command_lists = std::array{cmd.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
    device.destroy_buffer(visible);
    device.destroy_buffer(commands);
    device.destroy_buffer(count);
    device.destroy_image(color);
    device.destroy_image(depth);
}
