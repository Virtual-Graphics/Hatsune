#include "terrain.hpp"
#include <hatsune_shaders/cull_tiles.spv.hpp>
#include <hatsune_shaders/sky_color.spv.hpp>
#include <hatsune_shaders/sky_vertex.spv.hpp>
#include <hatsune_shaders/terrain_color.spv.hpp>
#include <hatsune_shaders/terrain_direct.spv.hpp>
#include <hatsune_shaders/terrain_task.spv.hpp>
#include <ppm.hpp>

#include <algorithm>
#include <iostream>
#include <string_view>

void Terrain::draw(hs::CommandRecorder & cmd, hs::ImageViewId color, hs::ImageViewId depth, hs::DeviceAddress emitted) const
{
    auto pass = std::move(cmd).begin_renderpass({
        .color_attachments = {{.image_view = color, .load_op = hs::AttachmentLoadOp::DONT_CARE}},
        .depth_attachment = hs::RenderAttachmentInfo{
            .image_view = depth, .load_op = hs::AttachmentLoadOp::CLEAR,
            .store_op = hs::AttachmentStoreOp::DONT_CARE, .clear_value = hs::DepthValue{1, 0},
        },
        .render_area = {.width = extent.x, .height = extent.y},
    });
    pass.set_pipeline(sky);
    pass.draw({.vertex_count = 3});
    pass.set_pipeline(terrain);
    pass.push_data(mesh::Params{.emitted = emitted, .tiles = {columns, rows}, .showMeshlets = show_meshlets});
    constexpr auto batches = (tile_count + TASK_BATCH_SIZE - 1) / TASK_BATCH_SIZE;
    pass.draw_mesh_tasks({.x = use_task ? batches : tile_count, .y = 1, .z = 1});
    cmd = std::move(pass).end_renderpass();
}

auto main(int argc, char ** argv) -> int
try
{
    bool use_task = true, show_meshlets = false;
    auto render = &Terrain::manual;
    char const * path = nullptr;
    for (int i = 1; i < argc; ++i)
    {
        auto arg = std::string_view(argv[i]);
        if (arg == "--task" || arg == "--mesh-only")
            use_task = arg == "--task";
        else if (arg == "--meshlets")
            show_meshlets = true;
        else if (arg == "--manual")
            render = &Terrain::manual;
#ifdef HATSUNE_SAMPLE_TASK_GRAPH
        else if (arg == "--graph")
            render = &Terrain::graph;
#endif
        else if (!arg.starts_with('-') && !path)
            path = argv[i];
        else
        {
            std::cerr << "Unknown or unavailable argument: " << arg << '\n';
            return 1;
        }
    }
    if (!path)
        path = "valley.ppm";
    auto instance = hs::create_instance({.app_name = "Hatsune | Valley"});
    auto selected = instance.try_choose_device(hs::ImplicitFeatureFlagBits::MESH_SHADER);
    if (!selected)
    {
        std::cerr << "No compatible device with Mesh and Task Shader support\n";
        return 77;
    }
    auto device = instance.create_device(*selected);
    auto terrain_info = hs::RasterPipelineInfo{
        .mesh_shader_info = use_task ? hs::shaders::terrain_task::shader_info() : mesh::shader_info(),
        .fragment_shader_info = hs::shaders::terrain_color::shader_info(),
        .color_attachments = {{.format = color_format}},
        .depth_test = hs::DepthTestInfo{.depth_attachment_format = depth_format, .enable_depth_write = true},
        .push_data_size = mesh::push_data_size,
    };
    if (use_task)
        terrain_info.task_shader_info = hs::shaders::cull_tiles::shader_info();
    Terrain valley{
        .device = device,
        .sky = device.create_raster_pipeline({
            .vertex_shader_info = hs::shaders::sky_vertex::shader_info(),
            .fragment_shader_info = hs::shaders::sky_color::shader_info(),
            .color_attachments = {{.format = color_format}},
            .depth_test = hs::DepthTestInfo{.depth_attachment_format = depth_format},
            .push_data_size = 0,
        }),
        .terrain = device.create_raster_pipeline(terrain_info),
        .pixels = device.create_buffer({.size = pixel_bytes, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM}),
        .flags = device.create_buffer({.size = flag_bytes, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM}),
        .use_task = use_task,
        .show_meshlets = show_meshlets,
    };
    (valley.*render)();
    auto flags = device.buffer_host_address_as<hs::u32>(valley.flags).value();
    auto emitted = std::count(flags, flags + tile_count, 1u);
    sample::write_ppm(path, extent.x, extent.y, {device.buffer_host_address_as<hs::u8>(valley.pixels).value(), pixel_bytes});
    std::cout << device.properties().device_name << ": " << emitted << '/' << tile_count << " meshlets, wrote " << path << '\n';
    return 0;
}
catch (std::exception const & error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
