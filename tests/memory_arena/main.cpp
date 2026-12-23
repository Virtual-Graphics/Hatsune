#include "impl_core.hpp"

#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
    void check(bool condition, char const * message)
    {
        if (!condition)
            throw std::runtime_error(message);
    }

    template <typename Exception>
    void expect_failure(auto request)
    {
        try
        {
            request();
        }
        catch (Exception const &)
        {
            return;
        }
        throw std::runtime_error("invalid allocation succeeded");
    }

    void check_end(MemoryArena const & arena, void const * end)
    {
        check(arena.current_memory_used_size <= arena.current_memory_size, "allocation exceeds block");
        check(arena.memory + arena.current_memory_used_size == end, "cursor does not follow allocation");
        check(arena.total_used_size == arena.previous_memory_size + arena.current_memory_used_size, "wrong total usage");
        check(arena.total_size == arena.previous_memory_size + arena.current_memory_size, "wrong total capacity");
    }

    void task_resources()
    {
        // TaskGraph copies the image name immediately before allocating typed records.
        MemoryArena arena{"TaskGraph task memory pool", 1024};
        auto const name = arena.allocate_copy_string("Palette/Color");
        auto * value = arena.allocate_trivial_single<u64>();
        check(reinterpret_cast<std::uintptr_t>(value) % alignof(u64) == 0, "misaligned record after image name");
        check_end(arena, value + 1);
        *value = 39;
        arena.allocate_copy_string("ab");
        auto const records = arena.allocate_trivial_span_fill<u64>(3, 17);
        check_end(arena, records.data() + records.size());
        check(name == "Palette/Color" && *value == 39 && records[2] == 17, "overlapping allocations");
        auto const count = arena.allocations_made;
        check(arena.allocate_trivial_span<u64>(0).empty() && arena.allocations_made == count, "empty allocation advanced arena");
        check_end(arena, records.data() + records.size());
    }

    void growth_and_clear()
    {
        MemoryArena arena{"abc", 48};
        auto const old = arena.allocate_trivial_span_fill<u8>(27, 42);
        auto const next = arena.allocate_trivial_span<u64>(3);
        check(arena.owned_memory_count == 2, "expected a new block");
        check_end(arena, next.data() + next.size());
        next[2] = 39;
        // The alignment alone can exceed both the payload and the old block size.
        auto const large = arena.allocate_trivial_span<u8>(256, 4096);
        check(reinterpret_cast<std::uintptr_t>(large.data()) % 4096 == 0, "misaligned allocation after growth");
        check_end(arena, large.data() + large.size());
        check(old[26] == 42 && next[2] == 39 && arena.name == "abc", "growth invalidated an old block");
        arena.clear();
        check(arena.owned_memory_count == 1 && arena.name == "abc", "clear lost arena name or retained old blocks");
        check_end(arena, arena.name.data() + arena.name.size() + 1);
        arena.clear(); // The name already lives in the retained block.
        auto * value = arena.allocate_trivial_single<u64>();
        check(reinterpret_cast<std::uintptr_t>(value) % alignof(u64) == 0 && arena.name == "abc", "misaligned reuse");
        check_end(arena, value + 1);
    }

    void external_storage()
    {
        alignas(64) std::array<u8, 81> storage{};
        MemoryArena arena{"x", std::span{storage}.subspan(1, 79)};
        auto const values = arena.allocate_trivial_span<u64>(2, 64);
        check(static_cast<void *>(values.data()) == storage.data() + 64, "alignment must include external base address");
        check_end(arena, storage.data() + 80);
        values[1] = 39;
        expect_failure<std::bad_alloc>([&] { arena.allocate_trivial_single<u8>(); });
        check_end(arena, storage.data() + 80);
        check(storage.front() == 0 && storage.back() == 0 && values[1] == 39, "external buffer was overwritten");
        arena.clear();
        check(arena.allocate_trivial_span<u64>(2, 64).data() == values.data(), "external storage was not reused");

        // Enough room for the payload, but one byte short once alignment is included.
        MemoryArena short_arena{"x", std::span{storage}.subspan(1, 78)};
        expect_failure<std::bad_alloc>([&] { short_arena.allocate_trivial_span<u64>(2, 64); });
        check_end(short_arena, storage.data() + 3);
    }

    void limits()
    {
        MemoryArena arena{{}, 0};
        check(arena.owned_memory_count == 1 && arena.name.empty(), "initial block did not reserve header and name");
        expect_failure<std::invalid_argument>([&] { arena.allocate_trivial_span<u64>(1, 1); });
        expect_failure<std::invalid_argument>([&] { arena.allocate_trivial_span<u8>(1, 3); });
        expect_failure<std::bad_alloc>([&] { arena.allocate_trivial_span<u64>(std::numeric_limits<usize>::max() / sizeof(u64) + 1); });
        expect_failure<std::bad_alloc>([&] { arena.allocate_trivial_span<u8>(std::numeric_limits<usize>::max()); });
        check_end(arena, arena.name.data() + 1);
    }
}

int main() try
{
    task_resources();
    growth_and_clear();
    external_storage();
    limits();
}
catch (std::exception const & error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
