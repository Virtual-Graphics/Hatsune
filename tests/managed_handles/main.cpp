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

    if (device.wait_on_submit({.queue_submit_index = device.latest_submit_index() + 1, .timeout = 0}))
        return 1;
    timeline.signal_value(23);
    auto recorder = device.create_command_recorder({.name = "recorder"});
    auto const buffer = device.create_buffer({.size = 64});
    recorder.clear_buffer({.buffer = buffer, .size = 64, .clear_value = 39});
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
    binary = {};
    if (!device.wait_on_submit({.queue_submit_index = last}) || !device.wait_on_submit({.queue_submit_index = last, .timeout = 0}))
        return 1;
    device.collect_garbage();
    if (device.is_id_valid(buffer) || !timeline.wait_for_value(39, 0) || timeline.value() != 39)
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
