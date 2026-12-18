#include <hatsune/hatsune.hpp>
#include <hatsune/utils/pipeline_manager.hpp>
#include <hatsune/utils/task_graph.hpp>

#include <iostream>
#include <string_view>

auto main(int argc, char ** argv) -> int
{
    auto instance = hatsune::create_instance({});
    auto const selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    std::cout << "Device: " << device.properties().device_name << std::endl;

    auto manager = hatsune::PipelineManager({
        .device = device,
        .root_paths = {HATSUNE_SAMPLE_PATH},
        .default_entry_point = "fill",
    });
    bool const inline_source = argc == 2 && std::string_view{argv[1]} == "--inline";
    bool const bindless = argc == 2 && std::string_view{argv[1]} == "--bindless";
    auto result = manager.add_compute_pipeline({
        .source = inline_source ? hatsune::ShaderSource{hatsune::ShaderCode{"#include \"fill.slang\"\n"}}
                                : hatsune::ShaderSource{hatsune::ShaderFile{"fill.slang"}},
        .defines = {{"USE_BINDLESS", bindless ? "1" : "0"}},
        .push_constant_size = bindless ? sizeof(hatsune::BufferId) : sizeof(hatsune::DeviceAddress),
    });
    if (result.is_err())
    {
        std::cerr << result.message() << '\n';
        return 1;
    }

    constexpr hatsune::u32 count = 64;
    constexpr auto size = count * sizeof(hatsune::u32);
    auto readback = device.create_buffer({
        .size = size,
        .memory_flags = hatsune::MemoryFlagBits::HOST_ACCESS_RANDOM,
        .name = "readback",
    });
    {
        auto graph = hatsune::TaskGraph({.device = device, .name = "Slang readback"});
        auto output = graph.create_task_buffer({.size = size, .name = "output"});
        auto staging = graph.register_buffer(hatsune::ExternalTaskBuffer({.buffer = readback, .name = "readback"}));

        graph.add_task(hatsune::InlineTask::Compute("fill")
                           .writes(output)
                           .executes([output, bindless, pipeline = result.value().get()](hatsune::TaskInterface ti)
                                     {
                                         ti.recorder.set_pipeline(*pipeline);
                                         if (bindless)
                                             ti.recorder.push_constant(ti.id(output));
                                         else
                                             ti.recorder.push_constant(ti.device_address(output).value());
                                         ti.recorder.dispatch({count / 32, 1, 1}); }));
        graph.copy_buffer_to_buffer({.src_buffer = output, .dst_buffer = staging});
        // Declare host visibility here; the CPU must still wait for completion below.
        graph.add_task(hatsune::InlineTask::Transfer("host read")
                           .host.reads(staging)
                           .executes([](hatsune::TaskInterface) {}));
        graph.submit({});
        graph.complete({});
        graph.execute({});
        device.wait_idle();
    }

    auto const * values = device.buffer_host_address_as<hatsune::u32>(readback).value();
    bool passed = true;
    for (hatsune::u32 i = 0; i < count; ++i)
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
