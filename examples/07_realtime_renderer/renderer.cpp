#include "renderer.hpp"

#include <hatsune_shaders/composite.hpp>
#include <hatsune_shaders/orrery.hpp>
#include <hatsune_shaders/tonemap.hpp>

#include <stdexcept>

namespace draw = hs::shaders::orrery;
namespace post = hs::shaders::tonemap;
namespace blit = hs::shaders::composite;

namespace
{
    constexpr auto hdr_format = hs::Format::R16G16B16A16_SFLOAT;
    constexpr auto depth_format = hs::Format::D32_SFLOAT;

    template <typename T>
    auto checked(hs::Result<T> result) -> T
    {
        if (!result)
            throw std::runtime_error(result.message());
        return std::move(result.value());
    }
} // namespace

Pipelines::Pipelines(hs::Device const & device, hs::Format surface)
    : manager{{.device = device, .root_paths = {HATSUNE_SAMPLE_PATH, HATSUNE_SHADER_INCLUDE_DIR}}}
{
    auto stage = [](char const * entry)
    {
        return hs::ShaderCompileInfo{.source = hs::ShaderFile{"scene.slang"}, .entry_point = entry, .expected_push_layout = draw::push_layout};
    };
    forward = checked(manager.add_raster_pipeline({
        .vertex_shader_info = stage(draw::source_entry),
        .fragment_shader_info = stage("shade"),
        .color_attachments = {{.format = hdr_format}},
        .depth_test = hs::DepthTestInfo{.depth_attachment_format = depth_format, .enable_depth_write = true},
        .push_data_size = draw::push_data_size,
        .name = "Orrery",
    }));
    sky = checked(manager.add_raster_pipeline({
        .vertex_shader_info = stage("horizon"),
        .fragment_shader_info = stage("sky"),
        .color_attachments = {{.format = hdr_format}},
        .depth_test = hs::DepthTestInfo{.depth_attachment_format = depth_format, .depth_test_compare_op = hs::CompareOp::EQUAL},
        .push_data_size = draw::push_data_size,
        .name = "Sunset",
    }));
    tonemap = checked(manager.add_compute_pipeline({
        .source = hs::ShaderFile{"tonemap.slang"},
        .entry_point = post::source_entry,
        .expected_push_layout = post::push_layout,
        .expected_thread_group_size = post::thread_group_size,
        .push_data_size = post::push_data_size,
        .name = "Tone mapping",
    }));
    if (surface != hs::Format::UNDEFINED)
    {
        auto source = hs::ShaderFile{"composite.slang"};
        composite = checked(manager.add_raster_pipeline({
            .vertex_shader_info = hs::ShaderCompileInfo{.source = source, .entry_point = "fullscreen", .expected_push_layout = blit::push_layout},
            .fragment_shader_info = hs::ShaderCompileInfo{.source = source, .entry_point = blit::source_entry, .expected_push_layout = blit::push_layout},
            .color_attachments = {{.format = surface}},
            .push_data_size = blit::push_data_size,
            .name = "Composite",
        }));
    }
}

auto Frame::draw_params() const
{
    return draw::Params{.camera = {view.yaw, view.pitch, view.distance, float(extent.x) / float(extent.y)}};
}

Frame::Frame(Scene const & scene, Pipelines const & pipelines, hs::Extent2D size, std::optional<hs::Swapchain> swapchain)
    : device{scene.device}, extent{size},
      graph{hs::TaskGraphInfo{.device = device, .swapchain = swapchain, .name = "Orrery"}}
{
    auto const area = hs::Rect2D{.width = size.x, .height = size.y};
    auto const dimensions = hs::Extent3D{size.x, size.y, 1};
    auto const vertices = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = scene.vertices, .name = "vertices"}));
    auto const enamel = graph.register_image(hs::ExternalTaskImage({.image = scene.enamel, .is_general_layout = true, .name = "enamel"}));
    auto const poses = graph.create_task_buffer({.size = sizeof(Poses), .name = "poses"});
    auto const hdr = graph.create_task_image({.format = hdr_format, .size = dimensions, .name = "HDR"});
    auto const depth = graph.create_task_image({.format = depth_format, .size = dimensions, .name = "depth"});
    auto const ldr = graph.create_task_image({.format = hs::Format::R8G8B8A8_UNORM, .size = dimensions, .name = "display RGB"});

    auto upload_poses = [this, poses](hs::TaskInterface ti)
    {
        auto upload = ti.allocator->allocate_fill(animate(view.seconds), 16).value();
        ti.recorder.copy_buffer_to_buffer({
            .src_buffer = ti.allocator->buffer(),
            .dst_buffer = ti.id(poses),
            .src_offset = upload.buffer_offset,
            .size = sizeof(Poses),
        });
    };
    graph.add_task(hs::TransferTask("Upload poses").writes(poses).executes(upload_poses));

    auto forward = [=, this, &pipelines, &scene](hs::TaskInterface ti)
    {
        auto params = draw_params();
        params.filter = scene.filter;
        ti.bind(params.vertices, vertices);
        ti.bind(params.poses, poses);
        ti.bind(params.enamel, enamel);
        auto render = std::move(ti.recorder).begin_renderpass({
            .color_attachments = {{.image_view = ti.view(hdr), .load_op = hs::AttachmentLoadOp::CLEAR}},
            .depth_attachment = hs::RenderAttachmentInfo{
                .image_view = ti.view(depth),
                .load_op = hs::AttachmentLoadOp::CLEAR,
                .clear_value = hs::DepthValue{1, 0},
            },
            .render_area = area,
        });
        render.set_pipeline(*pipelines.forward);
        for (auto const & mesh : scene.meshes)
        {
            render.push_data(params);
            render.draw(mesh);
            ++params.objectIndex;
        }
        ti.recorder = std::move(render).end_renderpass();
    };
    graph.add_task(hs::RasterTask("Forward")
                       .reads(hs::TaskStages::VERTEX_SHADER, vertices, poses)
                       .samples(hs::TaskStages::FRAGMENT_SHADER, enamel)
                       .writes(hs::TaskStages::COLOR_ATTACHMENT, hdr)
                       .writes(hs::TaskStages::DEPTH_STENCIL_ATTACHMENT, depth)
                       .executes(forward));

    // Load both attachments and fill only the untouched, far-depth pixels.
    auto sky = [=, this, &pipelines](hs::TaskInterface ti)
    {
        auto render = std::move(ti.recorder).begin_renderpass({
            .color_attachments = {{.image_view = ti.view(hdr), .load_op = hs::AttachmentLoadOp::LOAD}},
            .depth_attachment = hs::RenderAttachmentInfo{
                .image_view = ti.view(depth),
                .load_op = hs::AttachmentLoadOp::LOAD,
                .store_op = hs::AttachmentStoreOp::DONT_CARE,
            },
            .render_area = area,
        });
        render.set_pipeline(*pipelines.sky);
        render.push_data(draw_params());
        render.draw({.vertex_count = 3});
        ti.recorder = std::move(render).end_renderpass();
    };
    graph.add_task(hs::RasterTask("Sky")
                       .reads_writes(hs::TaskStages::COLOR_ATTACHMENT, hdr)
                       .reads_writes(hs::TaskStages::DEPTH_STENCIL_ATTACHMENT, depth)
                       .executes(sky));

    auto tonemap = [=, this, &pipelines](hs::TaskInterface ti)
    {
        post::Params params{.size = {size.x, size.y}, .exposure = view.exposure};
        ti.bind(params.hdr, hdr);
        ti.bind(params.ldr, ldr);
        ti.recorder.set_pipeline(*pipelines.tonemap);
        ti.recorder.push_data(params);
        constexpr auto group = post::thread_group_size;
        ti.recorder.dispatch({(size.x + group[0] - 1) / group[0], (size.y + group[1] - 1) / group[1], 1});
    };
    graph.add_task(hs::ComputeTask("Tone mapping").samples(hdr).writes(ldr).executes(tonemap));

    if (swapchain)
    {
        backbuffer = hs::ExternalTaskImage({.is_swapchain_image = true, .name = "swapchain"});
        auto const target = graph.register_image(backbuffer);
        bool const srgb = swapchain->get_format() == hs::Format::B8G8R8A8_SRGB || swapchain->get_format() == hs::Format::R8G8B8A8_SRGB;
        auto composite = [=, &pipelines](hs::TaskInterface ti)
        {
            blit::Params params{.srgbAttachment = srgb};
            ti.bind(params.ldr, ldr);
            auto render = std::move(ti.recorder).begin_renderpass({
                .color_attachments = {{.image_view = ti.view(target)}},
                .render_area = area,
            });
            render.set_pipeline(*pipelines.composite);
            render.push_data(params);
            render.draw({.vertex_count = 3});
            ti.recorder = std::move(render).end_renderpass();
        };
        graph.add_task(hs::RasterTask("Composite")
                           .samples(hs::TaskStages::FRAGMENT_SHADER, ldr)
                           .writes(hs::TaskStages::COLOR_ATTACHMENT, target)
                           .executes(composite));
    }
    else
    {
        readback = device.create_buffer({.size = 4ull * size.x * size.y, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
        auto const output = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = readback, .name = "readback"}));
        auto read_pixels = [=](hs::TaskInterface ti)
        {
            ti.recorder.copy_image_to_buffer({.src_image = ti.id(ldr), .image_extent = dimensions, .dst_buffer = ti.id(output)});
        };
        graph.add_task(hs::TransferTask("Readback").reads(ldr).writes(output).executes(read_pixels));
        graph.add_task(hs::TransferTask("Host").reads(hs::TaskStages::HOST, output).executes([](hs::TaskInterface) {}));
    }
    graph.submit();
    if (swapchain)
        graph.present();
    graph.complete();
}

Frame::~Frame()
{
    completion.wait(device);
    if (!readback.is_empty())
        device.destroy_buffer(readback);
}

void Frame::render(View next, hs::ImageId image)
{
    completion.wait(device);
    view = next;
    if (!image.is_empty())
        backbuffer.set_image(image);
    completion = graph.execute();
}

auto Frame::pixels() const -> std::span<hs::u8 const>
{
    completion.wait(device);
    return {device.buffer_host_address_as<hs::u8>(readback).value(), 4ull * extent.x * extent.y};
}
