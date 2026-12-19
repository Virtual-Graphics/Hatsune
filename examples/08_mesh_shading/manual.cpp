#include "terrain.hpp"

void Terrain::manual()
{
    using namespace hs::AccessConsts;
    auto color = device.create_image({.format = color_format, .size = extent,
                                      .usage = hs::ImageUsageFlagBits::COLOR_ATTACHMENT | hs::ImageUsageFlagBits::TRANSFER_SRC});
    auto depth = device.create_image({.format = depth_format, .size = extent, .usage = hs::ImageUsageFlagBits::DEPTH_STENCIL_ATTACHMENT});
    auto cmd = device.create_command_recorder({});
    cmd.clear_buffer({.buffer = flags, .size = flag_bytes});
    cmd.pipeline_barrier({.src_access = TRANSFER_WRITE, .dst_access = MESH_SHADER_WRITE});
    cmd.pipeline_image_barrier({.dst_access = COLOR_ATTACHMENT_OUTPUT_WRITE, .image = color, .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
    cmd.pipeline_image_barrier({.dst_access = EARLY_FRAGMENT_TESTS_READ_WRITE | LATE_FRAGMENT_TESTS_READ_WRITE,
                                .image = depth, .layout_operation = hs::ImageLayoutOperation::TO_GENERAL});
    draw(cmd, color.default_view(), depth.default_view(), device.device_address(flags).value());

    cmd.pipeline_barrier({.src_access = COLOR_ATTACHMENT_OUTPUT_WRITE, .dst_access = TRANSFER_READ});
    cmd.copy_image_to_buffer({.src_image = color, .image_extent = extent, .dst_buffer = pixels});
    cmd.pipeline_barrier({.src_access = TRANSFER_WRITE | MESH_SHADER_WRITE, .dst_access = HOST_READ});
    auto index = device.submit_commands({.command_lists = std::array{cmd.complete_current_commands()}});
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = index});
    device.destroy_image(depth);
    device.destroy_image(color);
}
