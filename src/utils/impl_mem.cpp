#include "../impl_core.hpp"

#include <hatsune/utils/mem.hpp>
#include <utility>

namespace hatsune
{
    RingBuffer::RingBuffer(RingBufferInfo info)
        : m_info{std::move(info)},
          m_buffer{m_info.device.create_buffer({
              .size = m_info.capacity,
              .memory_flags = m_info.prefer_device_memory ? MemoryFlagBits::HOST_ACCESS_SEQUENTIAL_WRITE : MemoryFlagBits::HOST_ACCESS_RANDOM,
              .name = m_info.name,
          })},
          buffer_device_address{m_info.device.device_address(m_buffer).value()},
          buffer_host_address{m_info.device.buffer_host_address(m_buffer).value()}
    {
    }

    void RingBuffer::swap(RingBuffer & other)
    {
        std::swap(m_info, other.m_info);
        pending.swap(other.pending);
        std::swap(unsubmitted_size, other.unsubmitted_size);
        std::swap(m_buffer, other.m_buffer);
        std::swap(buffer_device_address, other.buffer_device_address);
        std::swap(buffer_host_address, other.buffer_host_address);
        std::swap(claimed_start, other.claimed_start);
        std::swap(claimed_size, other.claimed_size);
    }

    RingBuffer::RingBuffer(RingBuffer && other)
    {
        swap(other);
    }

    auto RingBuffer::operator=(RingBuffer && other) -> RingBuffer &
    {
        RingBuffer replacement{std::move(other)};
        swap(replacement);
        return *this;
    }

    RingBuffer::~RingBuffer()
    {
        if (!m_buffer.is_empty())
            m_info.device.destroy_buffer(m_buffer);
    }

    auto RingBuffer::allocate(u32 size, u32 alignment) -> std::optional<Allocation>
    {
        u64 const capacity = m_info.capacity;
        if (size == 0 || size > capacity || alignment == 0 || m_buffer.is_empty())
            return std::nullopt;

        // The entire occupied arc, including alignment and wrap padding, is contiguous
        // in ring order. Its length distinguishes an empty pool from a full one.
        auto try_allocate = [&]() -> std::optional<Allocation>
        {
            u64 const tail = (u64{claimed_start} + claimed_size) % capacity;
            u64 const aligned = (tail + alignment - 1) / alignment * alignment;
            bool const wrap = aligned + size > capacity;
            u64 const required = (wrap ? capacity : aligned) - tail + size;
            if (required > capacity - claimed_size)
                return std::nullopt;

            claimed_size += static_cast<u32>(required);
            unsubmitted_size += static_cast<u32>(required);
            auto const offset = wrap ? 0u : static_cast<u32>(aligned);
            return Allocation{
                .device_address = buffer_device_address + offset,
                .host_address = static_cast<u8 *>(buffer_host_address) + offset,
                .buffer_offset = offset,
                .size = size,
            };
        };
        auto result = try_allocate();
        if (result || pending.empty())
            return result;
        reclaim_memory();
        return try_allocate();
    }

    void RingBuffer::reclaim_memory()
    {
        while (!pending.empty())
        {
            auto const & batch = pending.front();
            for (auto const & [queue, index] : batch.submissions.span())
                if (!m_info.device.wait_on_submit({.queue = queue, .queue_submit_index = index, .timeout = 0}))
                    return;
            claimed_size -= batch.size;
            claimed_start = claimed_size == 0 ? 0 : static_cast<u32>((u64{claimed_start} + batch.size) % m_info.capacity);
            pending.pop_front();
        }
    }

    auto RingBuffer::info() const -> RingBufferInfo const &
    {
        return m_info;
    }

    auto RingBuffer::buffer() const -> BufferId
    {
        return m_buffer;
    }

    void RingBuffer::reuse_memory_after_pending_submits()
    {
        if (unsubmitted_size != 0)
        {
            Batch batch{.size = unsubmitted_size};
            for (auto type : {QueueType::MAIN, QueueType::COMPUTE, QueueType::TRANSFER})
            {
                auto const count = m_info.device.queue_count(type);
                for (u32 i = 0; i < count; ++i)
                {
                    Queue const queue{type, i};
                    if (auto index = m_info.device.latest_queue_submit_index(queue); index != 0)
                        batch.submissions.push_back({queue, index});
                }
            }
            pending.push_back(batch);
            unsubmitted_size = 0;
        }
        reclaim_memory();
    }
} // namespace hatsune
