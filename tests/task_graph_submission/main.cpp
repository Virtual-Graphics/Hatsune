#include <hatsune/utils/task_graph.hpp>

#include <iostream>

namespace hs = hatsune;

auto main() -> int
{
    auto instance = hs::create_instance({});
    auto const selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    auto const producer = device.queue_count(hs::QueueType::COMPUTE) ? hs::QUEUE_COMPUTE_0 : hs::QUEUE_MAIN;
    std::cout << "Device: " << device.properties().device_name << ", producer: " << hs::to_string(producer) << '\n';

    auto const buffer = device.create_buffer({
        .size = sizeof(hs::u32),
        .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM,
        .name = "submission readback",
    });
    auto gate = device.create_timeline_semaphore({});
    auto done = device.create_timeline_semaphore({});
    auto const earlier = device.submit_commands({});
    auto const upload = device.submit_commands({
        .wait_timeline_semaphores = std::array{std::pair{gate, hs::u64{1}}},
    });
    bool valid = true;
    auto const execution = [&]
    {
        auto graph = hs::TaskGraph({.device = device, .name = "queue handoff"});
        auto const data = graph.create_task_buffer({.size = sizeof(hs::u32), .name = "data"});
        auto const readback = graph.register_buffer(hs::ExternalTaskBuffer({.buffer = buffer, .name = "readback"}));
        graph.clear_buffer({.buffer = data, .clear_value = 39, .queue = producer});
        graph.submit();
        graph.copy_buffer_to_buffer({.src_buffer = data, .dst_buffer = readback});
        graph.add_task(hs::TransferTask("host read").reads(hs::TaskStages::HOST, readback).executes([](hs::TaskInterface) {}));
        graph.submit();
        graph.complete();
        // The first segment may run on another queue. It must wait for the highest
        // index, not just the last occurrence in the list. No CPU wait in execute().
        auto result = graph.execute(std::array{std::pair{hs::QUEUE_MAIN, upload}, std::pair{hs::QUEUE_MAIN, earlier}});
        auto index = device.latest_queue_submit_index(producer);
        valid &= !device.wait_on_submit({.queue = producer, .queue_submit_index = index, .timeout = 20'000'000});
        gate.signal_value(1);
        return result;
    }();

    // The execution must remain usable after the graph and its transient buffer are gone.
    device.collect_garbage();
    bool main_seen = false;
    bool producer_seen = false;
    for (auto const & [queue, index] : execution.submissions.span())
    {
        main_seen |= queue == hs::QUEUE_MAIN;
        producer_seen |= queue == producer;
        valid &= index != 0 && index == device.latest_queue_submit_index(queue);
    }
    valid &= main_seen && producer_seen && execution.submissions.size() == (producer == hs::QUEUE_MAIN ? 1 : 2);
    // A subsequent GPU submission can depend on this same snapshot without a CPU round-trip.
    auto const follow_up = device.submit_commands({
        .signal_timeline_semaphores = std::array{std::pair{done, hs::u64{1}}},
        .wait_queue_submit_indices = execution.submissions.span(),
    });
    execution.wait(device);
    auto const value = *device.buffer_host_address_as<hs::u32>(buffer).value();
    device.wait_on_submit({.queue = hs::QUEUE_MAIN, .queue_submit_index = follow_up});
    valid &= done.value() == 1;
    device.destroy_buffer(buffer);
    device.collect_garbage();
    if (!valid || value != 39)
    {
        std::cerr << "Invalid submission list or readback: " << value << '\n';
        return 1;
    }
    return 0;
}
