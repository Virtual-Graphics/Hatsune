#include <hatsune/utils/task_graph.hpp>
#ifdef HATSUNE_OFFLINE
#include <hatsune_shaders/fill_address.spv.hpp>
#include <hatsune_shaders/fill_bindless.spv.hpp>
#include <hatsune_shaders/fill_image.spv.hpp>
#else
#include <hatsune/utils/pipeline_manager.hpp>
#include <hatsune_shaders/fill_address.hpp>
#include <hatsune_shaders/fill_bindless.hpp>
#include <hatsune_shaders/fill_image.hpp>
#endif

#include <iostream>
#include <string_view>

namespace hs = hatsune;
namespace address = hs::shaders::fill_address;
namespace bindless = hs::shaders::fill_bindless;
namespace image = hs::shaders::fill_image;

template <typename Field, typename View>
concept Bindable = requires(hs::TaskInterface const & ti, Field & field, View view) { ti.bind(field, view); };
static_assert(Bindable<hs::TlasId, hs::TaskTlasView> && !Bindable<hs::TlasId, hs::TaskBufferView>);
static_assert(!Bindable<hs::BufferId, hs::TaskImageView> && !Bindable<hs::ImageViewId, hs::TaskBufferView>);
static_assert(!Bindable<hs::DeviceAddress, hs::TaskImageView> && !Bindable<hs::SamplerId, hs::TaskImageView>);

template <typename Params>
auto run(hs::Device & device, [[maybe_unused]] bool inline_source = false) -> int
{
    constexpr bool use_id = std::is_same_v<Params, bindless::Params>;
    constexpr bool use_image = std::is_same_v<Params, image::Params>;
#ifdef HATSUNE_OFFLINE
    auto pipeline = device.create_compute_pipeline({
        .shader_info = use_image ? image::shader_info() : use_id ? bindless::shader_info() : address::shader_info(),
        .push_data_size = sizeof(Params),
    });
#else
    auto manager = hs::PipelineManager({.device = device, .root_paths = {HATSUNE_SAMPLE_PATH, HATSUNE_SHADER_INCLUDE_DIR}});
    auto result = manager.add_compute_pipeline({
        .source = inline_source ? hs::ShaderSource{hs::ShaderCode{"#include \"fill.slang\"\n"}} : hs::ShaderSource{hs::ShaderFile{"fill.slang"}},
        .entry_point = address::source_entry,
        .defines = {{"USE_BINDLESS", use_id ? "1" : "0"}, {"USE_IMAGE", use_image ? "1" : "0"}},
        .expected_push_layout = use_image ? image::push_layout : use_id ? bindless::push_layout : address::push_layout,
        .expected_thread_group_size = address::thread_group_size,
        .push_data_size = sizeof(Params),
    });
    if (result.is_err())
    {
        std::cerr << result.message() << '\n';
        return 1;
    }
    auto const & pipeline = *result.value();
#endif
    constexpr hs::u32 count = 64;
    constexpr auto size = count * sizeof(hs::u32);
    static_assert(address::thread_group_size == bindless::thread_group_size && address::thread_group_size == image::thread_group_size);
    constexpr auto width = address::thread_group_size[0];
    static_assert(count % width == 0);
    auto readback = device.create_buffer({.size = size, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM, .name = "readback"});
    {
        auto graph = hs::TaskGraph({.device = device, .name = "Slang readback"});
        auto staging = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = readback, .name = "readback"}));
        auto fill = [&pipeline](auto output)
        {
            return [output, &pipeline](hs::TaskInterface ti)
            {
                Params params{};
                ti.bind(params.destination, output);
                ti.recorder.set_pipeline(pipeline);
                ti.recorder.push_data(params);
                ti.recorder.dispatch({count / width, 1, 1});
            };
        };
        if constexpr (use_image)
        {
            auto output = graph.create_task_image({.format = hs::Format::R32_UINT, .size = {count, 1, 1}, .name = "output"});
            graph.add_task(hs::ComputeTask("fill").writes(hs::ImageViewType::REGULAR_2D, output).executes(fill(output)));
            graph.add_task(hs::TransferTask("copy").reads(output).writes(staging).executes([=](hs::TaskInterface ti)
            {
                ti.recorder.copy_image_to_buffer({.src_image = ti.id(output), .image_extent = {count, 1, 1}, .dst_buffer = ti.id(staging)});
            }));
        }
        else
        {
            auto output = graph.create_task_buffer({.size = size, .name = "output"});
            graph.add_task(hs::ComputeTask("fill").writes(output).executes(fill(output)));
            graph.copy_buffer_to_buffer({.src_buffer = output, .dst_buffer = staging});
        }
        graph.add_task(hs::TransferTask("host read").reads(hs::TaskStages::HOST, staging).executes([](hs::TaskInterface) {}));
        graph.submit();
        graph.complete();
        graph.execute().wait(device);
    }

    auto const * values = device.buffer_host_address_as<hs::u32>(readback).value();
    bool passed = true;
    for (hs::u32 i = 0; i < count; ++i)
    {
        auto const expected = 3 * i + 39;
        if (values[i] != expected)
        {
            std::cerr << "Element " << i << ": expected " << expected << ", got " << values[i] << '\n';
            passed = false;
            break;
        }
    }
    device.destroy_buffer(readback);
    device.collect_garbage();
    return passed ? 0 : 1;
}

auto main(int argc, char ** argv) -> int
{
    auto instance = hs::create_instance({});
    auto const selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    std::cout << "Device: " << device.properties().device_name << std::endl;
    auto const mode = argc == 2 ? std::string_view{argv[1]} : "";
    if (mode == "--image")
        return run<image::Params>(device);
    if (mode == "--bindless")
        return run<bindless::Params>(device);
    return run<address::Params>(device, mode == "--inline");
}
