#include <hatsune/hatsune.hpp>

#include <array>
#include <utility>

namespace hs = hatsune;

static auto check_ownership(auto & handle) -> bool
{
    auto * original = handle.get();
    // Exercise self-assignment while the handle is still the sole owner.
    auto & alias = handle;
    handle = alias;
    if (!handle.is_valid() || handle.get() != original)
        return false;
    auto copy = handle;
    handle = {};
    if (handle.is_valid() || copy.get() != original)
        return false;
    auto moved = std::move(copy);
    handle = std::move(moved);
    return !copy.is_valid() && !moved.is_valid() && handle.get() == original;
}

auto main() -> int
{
    auto instance = hs::create_instance({.app_name = "managed handles"});
    auto selected = instance.try_choose_device({}, {});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    if (!check_ownership(device))
        return 1;

    auto timeline = device.create_timeline_semaphore({.initial_value = 7, .name = "timeline"});
    auto binary = device.create_binary_semaphore({.name = "binary"});
    auto event = device.create_event({.name = "event"});
    auto queries = device.create_timeline_query_pool({.query_count = 2, .name = "timestamps"});
    if (!check_ownership(timeline) || !check_ownership(binary) || !check_ownership(event) || !check_ownership(queries))
        return 1;
    if (timeline.info().initial_value != 7 || timeline.value() != 7 || timeline.wait_for_value(8, 0) ||
        binary.info().name.view() != "binary" || event.info().name.view() != "event" || queries.info().query_count != 2)
        return 1;

    auto const pending = queries.get_query_results(0, 2);
    if (!queries.get_query_results(2, 0).empty() || pending.size() != 4 || pending[1] || pending[3])
        return 1;
    auto memory = device.create_memory({.requirements = device.buffer_memory_requirements({.size = 64}),
                                        .flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
    if (!check_ownership(memory) || memory.info().requirements.size < 64 || memory.info().flags != hs::MemoryFlagBits::HOST_ACCESS_RANDOM)
        return 1;

    if (device.wait_on_submit({.queue_submit_index = device.latest_submit_index() + 1, .timeout = 0}))
        return 1;
    timeline.signal_value(23);
    auto recorder = device.create_command_recorder({.name = "recorder"});
    auto const buffer = device.create_buffer_from_memory_block({.buffer_info = {.size = 64}, .memory_block = memory});
    {
        auto const report = device.device_memory_report();
        if (report.buffer_list.size() != 1 || report.buffer_list.front().buffer != buffer || !report.buffer_list.front().block_allocated ||
            report.memory_block_list.size() != 1 || report.memory_block_list.front().handle.get() != memory.get() ||
            report.total_device_memory_use != report.memory_block_list.front().memory_size)
            return 1;
        auto const address = device.buffer_device_address(buffer);
        if (!address)
            return 1;
        auto const found = device.buffer_device_address_to_buffer(*address + 23);
        if (!found || found->buffer != buffer || found->offset != 23 || !device.inc_refcnt(buffer))
            return 1;
        device.destroy(buffer);
        if (!device.buffer_info(buffer) || device.buffer_info(buffer)->memory_flags != memory.info().flags)
            return 1;
    }
    recorder.reset_timestamps({.query_pool = queries, .start_index = 1, .count = 1});
    recorder.write_timestamp({.query_pool = queries, .pipeline_stage = hs::PipelineStageFlagBits::TOP_OF_PIPE, .query_index = 1});
    recorder.clear_buffer({.buffer = buffer, .size = 64, .clear_value = 39});
    std::array const barriers{hs::BarrierInfo{.src_access = hs::AccessConsts::TRANSFER_WRITE, .dst_access = hs::AccessConsts::TRANSFER_READ}};
    hs::EventSignalInfo const dependency{.barriers = barriers, .event = event};
    recorder.signal_event(dependency);
    recorder.wait_event(dependency);
    auto const readback = device.create_buffer({.size = 64, .memory_flags = hs::MemoryFlagBits::HOST_ACCESS_RANDOM});
    recorder.copy_buffer_to_buffer({.src_buffer = buffer, .dst_buffer = readback, .size = 64});
    recorder.reset_event({.event = event, .stage = hs::PipelineStageFlagBits::TRANSFER});
    recorder.destroy_buffer_deferred(buffer);
    auto commands = recorder.complete_current_commands();
    if (!check_ownership(commands) || recorder.info().name.view() != "recorder")
        return 1;
    device.submit_commands({
        .command_lists = std::array{commands},
        .signal_binary_semaphores = std::array{binary},
        .wait_timeline_semaphores = std::array{std::pair{timeline, hs::u64{23}}},
    });
    auto const last = device.submit_commands({
        .wait_binary_semaphores = std::array{binary},
        .signal_timeline_semaphores = std::array{std::pair{timeline, hs::u64{39}}},
    });
    commands = {};
    memory = {};
    binary = {};
    if (!device.wait_on_submit({.queue_submit_index = last}) || !device.wait_on_submit({.queue_submit_index = last, .timeout = 0}))
        return 1;
    if (*device.buffer_host_address_as<hs::u32>(readback).value() != 39)
        return 1;
    device.destroy_buffer(readback);
    auto const completed = queries.get_query_results(1, 1);
    if (completed.size() != 2 || !completed[1])
        return 1;
    device.collect_garbage();
    if (device.is_id_valid(buffer) || !timeline.wait_for_value(39, 0) || timeline.value() != 39)
        return 1;

    if (device.buffer_info(buffer) || device.buffer_device_address(buffer) || device.inc_refcnt(buffer) ||
        !device.device_memory_report().memory_block_list.empty())
        return 1;

    // A single batch larger than the submission path's stack storage.
    std::array<std::pair<hs::TimelineSemaphore, hs::u64>, 256> signals;
    hs::u64 value = 0;
    for (auto & pair : signals)
        pair = {device.create_timeline_semaphore({}), ++value};
    auto const large = device.submit_commands({.signal_timeline_semaphores = signals});
    if (!device.wait_on_submit({.queue_submit_index = large}))
        return 1;
    for (auto const & [semaphore, expected] : signals)
        if (semaphore.value() != expected)
            return 1;
    return 0;
}
