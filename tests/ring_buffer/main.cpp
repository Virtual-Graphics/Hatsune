#include <hatsune/hatsune.hpp>
#include <hatsune/utils/mem.hpp>

#include <array>
#include <iostream>
#include <limits>

namespace hs = hatsune;

auto main() -> int
{
    auto instance = hs::create_instance({});
    auto selected = instance.try_choose_device({});
    if (!selected)
        return 77;
    auto device = instance.create_device(*selected);
    hs::RingBufferInfo const info{.device = device, .capacity = 64};
    bool passed = true;
    auto check = [&](bool ok, char const * message)
    {
        if (!ok)
            std::cerr << message << '\n';
        passed &= ok;
    };
    {
        hs::RingBuffer pool(info);
        check(pool.allocate(64).has_value() && !pool.allocate(16), "full pool wrapped onto live data");
    }
    {
        hs::RingBuffer pool(info);
        check(pool.allocate(48).has_value() && !pool.allocate(32), "reclaimed an unsubmitted allocation");
        check(pool.allocate(16).value().buffer_offset == 48, "failed allocation changed the tail");
        pool.reuse_memory_after_pending_submits();
        check(pool.allocate(64).has_value(), "idle pool could not be reused");
    }
    if (!passed)
        return 1;
    {
        hs::RingBuffer pool(info);
        check(!pool.allocate(0) && !pool.allocate(1, 0) && !pool.allocate(65), "invalid request accepted");
        auto first = pool.allocate_fill(hs::u32{39}).value();
        check(!pool.allocate(1, std::numeric_limits<hs::u32>::max()), "alignment overflow");
        check(pool.allocate(48, 16).value().buffer_offset == 16 && !pool.allocate(1), "alignment padding not counted");
        check(*static_cast<hs::u32 *>(first.host_address) == 39, "staged data changed");
    }

    // Hold two batches independently on a real queue. Never exit before releasing the waits.
    auto gate = device.create_timeline_semaphore({});
    auto const queue = device.queue_count(hs::QueueType::COMPUTE) ? hs::QUEUE_COMPUTE_0 : hs::QUEUE_MAIN;
    auto hold = [&](hs::u64 value)
    {
        return device.submit_commands({.queue = queue, .wait_timeline_semaphores = std::array{std::pair{gate, value}}});
    };
    auto release = [&](hs::u64 value, hs::u64 index)
    {
        gate.signal_value(value);
        device.wait_on_submit({.queue = queue, .queue_submit_index = index});
    };
    hs::RingBuffer pool(info);
    check(pool.allocate(32).has_value(), "first batch failed");
    auto const a = hold(1);
    // Mark only AFTER the consumer is queued, never at allocation time.
    pool.reuse_memory_after_pending_submits();
    check(pool.allocate(16).has_value() && !pool.allocate(32), "pending first batch was recycled");
    auto const b = hold(2);
    pool.reuse_memory_after_pending_submits();
    hs::RingBuffer active(std::move(pool));
    release(1, a);
    // 16 bytes of wrap padding followed by an exact fit before the live [32,48) range.
    auto wrapped = active.allocate(32);
    check(wrapped && wrapped->buffer_offset == 0 && !active.allocate(1), "incorrect partial reclamation or wrap");
    release(2, b);
    check(!active.allocate(17), "unmarked wrap padding was lost");
    auto last = active.allocate(16);
    check(last && last->buffer_offset == 32, "second batch not released");

    auto const original = active.buffer();
    hs::RingBuffer moved(std::move(active));
    hs::RingBuffer target(info);
    auto const replaced = target.buffer();
    target = std::move(moved);
    check(target.buffer() == original && device.is_id_valid(original) && !device.is_id_valid(replaced), "move ownership");
    check(!target.allocate(1), "move lost live allocations");
    target.reuse_memory_after_pending_submits();
    check(target.allocate(64).has_value(), "empty ring did not recover its full capacity");
    return passed ? 0 : 1;
}
